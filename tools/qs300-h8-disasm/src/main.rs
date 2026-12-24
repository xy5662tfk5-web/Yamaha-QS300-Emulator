use h8_asm::{isa, Mode, Target};
use std::env;
use std::fs;
use std::process::ExitCode;

const ROM_BYTES: usize = 0x80000;

fn parse_hex(value: &str, label: &str) -> Result<usize, String> {
    let value = value.strip_prefix("0x").or_else(|| value.strip_prefix("0X")).unwrap_or(value);
    usize::from_str_radix(value, 16).map_err(|_| format!("invalid {label}: {value}"))
}

fn scan_direct_calls(rom: &[u8], target: usize) -> Vec<(usize, &'static str)> {
    let mut found = Vec::new();
    for pc in (0..rom.len().saturating_sub(3)).step_by(2) {
        let op = u16::from_be_bytes([rom[pc], rom[pc + 1]]);
        if op & 0xFF00 == 0x5500 {
            let displacement = (op as u8 as i8) as isize;
            if (pc as isize + 2 + displacement) as usize == target {
                found.push((pc, "BSR rel8 candidate"));
            }
        } else if op == 0x5C00 {
            let displacement = i16::from_be_bytes([rom[pc + 2], rom[pc + 3]]) as isize;
            if (pc as isize + 4 + displacement) as usize == target {
                found.push((pc, "BSR rel16 candidate"));
            }
        } else if op & 0xFF00 == 0x5E00 {
            let destination = (((op & 0x00FF) as usize) << 16)
                | u16::from_be_bytes([rom[pc + 2], rom[pc + 3]]) as usize;
            if destination == target {
                found.push((pc, "JSR abs24 candidate"));
            }
        }
    }
    found
}

fn usage() {
    eprintln!("Usage: qs300-h8-disasm <normalized-subcpu-rom.bin> <start-hex> <end-hex> [--limit count] [--scan-calls target-hex]");
    eprintln!("       Input must be the 512-KiB SubCPU ROM after MAME ROM_LOAD16_WORD_SWAP normalization.");
    eprintln!("       Example: qs300-h8-disasm subcpu.normalized.bin 09B14 09B88");
}

fn run() -> Result<(), String> {
    let mut args = env::args().skip(1);
    let path = args.next().ok_or_else(|| "missing ROM path".to_string())?;
    let start_arg = args.next().ok_or_else(|| "missing start address".to_string())?;
    let end_arg = args.next().ok_or_else(|| "missing end address".to_string())?;
    let start = parse_hex(&start_arg, "start address")?;
    let end = parse_hex(&end_arg, "end address")?;
    let mut limit = usize::MAX;
    let mut scan_calls: Option<usize> = None;

    while let Some(arg) = args.next() {
        if arg == "--limit" {
            let value = args.next().ok_or_else(|| "--limit needs a decimal count".to_string())?;
            limit = value.parse::<usize>().map_err(|_| "invalid --limit count".to_string())?;
        } else if arg == "--scan-calls" {
            let value = args.next().ok_or_else(|| "--scan-calls needs a target address".to_string())?;
            scan_calls = Some(parse_hex(&value, "call target")?);
        } else {
            return Err(format!("unknown option: {arg}"));
        }
    }

    let rom = fs::read(&path).map_err(|e| format!("cannot read {path}: {e}"))?;
    if rom.len() != ROM_BYTES {
        return Err(format!("expected a normalized 512-KiB SubCPU ROM (0x80000 bytes), got 0x{:X}", rom.len()));
    }
    if start >= end || end > rom.len() || start & 1 != 0 || end & 1 != 0 {
        return Err("range must be non-empty, even-aligned, and inside the 0x80000-byte ROM".to_string());
    }

    if let Some(call_target) = scan_calls {
        if call_target >= ROM_BYTES {
            return Err("--scan-calls target must be inside the 512-KiB ROM".to_string());
        }
        let hits = scan_direct_calls(&rom, call_target);
        println!("; aligned direct-call byte-pattern scan for 0x{call_target:05X} (candidates only; data bytes can resemble opcodes)");
        for (pc, kind) in hits {
            println!("; 0x{pc:05X}: {kind}");
        }
    }

    let target = Target::H8_300H;
    let mode = Mode::Advanced;
    let mut pc = start;
    let mut decoded_count = 0usize;
    let mut unknown_count = 0usize;
    let mut emitted = 0usize;

    while pc < end && emitted < limit {
        let tail = &rom[pc..end];
        match isa::decode_insn(tail, target, mode) {
            Ok(decoded) if decoded.len >= 2 && pc + decoded.len <= end => {
                let assembly = isa::disassemble_insn(decoded.insn, target, mode)
                    .unwrap_or_else(|_| "<render unsupported>".to_string());
                let bytes = tail[..decoded.len]
                    .iter()
                    .map(|b| format!("{b:02X}"))
                    .collect::<Vec<_>>()
                    .join(" ");
                println!("{pc:05X}: {bytes:<32} {assembly}");
                pc += decoded.len;
                decoded_count += 1;
            }
            _ => {
                println!("{pc:05X}: {:02X} {:02X}                          .word H'{:04X} ; undecoded",
                         tail[0], tail[1], u16::from_be_bytes([tail[0], tail[1]]));
                pc += 2;
                unknown_count += 1;
            }
        }
        emitted += 1;
    }

    println!("; range 0x{start:05X}..0x{end:05X}, decoded={decoded_count}, undecoded_words={unknown_count}, next=0x{pc:05X}");
    Ok(())
}

fn main() -> ExitCode {
    if let Err(error) = run() {
        eprintln!("qs300-h8-disasm: {error}");
        usage();
        return ExitCode::from(2);
    }
    ExitCode::SUCCESS
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn decodes_h8_300h_advanced_bsr_word() {
        let bytes = [0x5C, 0x00, 0x01, 0xA6];
        let decoded = isa::decode_insn(&bytes, Target::H8_300H, Mode::Advanced).unwrap();
        assert_eq!(decoded.len, 4);
        let text = isa::disassemble_insn(decoded.insn, Target::H8_300H, Mode::Advanced).unwrap();
        assert!(text.starts_with("BSR"), "{text}");
    }

    #[test]
    fn decodes_h8_300h_advanced_absolute_jsr() {
        let bytes = [0x5E, 0x00, 0x9B, 0x14];
        let decoded = isa::decode_insn(&bytes, Target::H8_300H, Mode::Advanced).unwrap();
        assert_eq!(decoded.len, 4);
        let text = isa::disassemble_insn(decoded.insn, Target::H8_300H, Mode::Advanced).unwrap();
        assert!(text.starts_with("JSR"), "{text}");
        assert!(text.contains("9B14"), "{text}");
    }

    #[test]
    fn decodes_h8_300h_advanced_displacement_load() {
        let bytes = [0x6E, 0x08, 0xFF, 0xFC];
        let decoded = isa::decode_insn(&bytes, Target::H8_300H, Mode::Advanced).unwrap();
        assert_eq!(decoded.len, 4);
        let text = isa::disassemble_insn(decoded.insn, Target::H8_300H, Mode::Advanced).unwrap();
        assert!(text.contains("ER0"), "{text}");
        assert!(text.contains("-4"), "{text}");
    }
}
