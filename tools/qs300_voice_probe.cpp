#include "qs300/bundle.hpp"
#include "qs300/swp00_sample_stream.hpp"

#include <algorithm>
#include <cstdint>
#include <fstream>
#include <iostream>
#include <string>
#include <unordered_map>
#include <vector>

namespace {
std::vector<std::string> split_pipe(const std::string& line) {
    std::vector<std::string> fields;
    std::size_t begin=0;
    for (;;) {
        const auto end=line.find('|',begin);
        if (end==std::string::npos) { fields.push_back(line.substr(begin)); return fields; }
        fields.push_back(line.substr(begin,end-begin)); begin=end+1U;
    }
}
bool number(const std::string& text,std::uint64_t& value) {
    try { std::size_t used=0; value=std::stoull(text,&used,0); return used==text.size(); }
    catch (...) { return false; }
}
struct Sample {
    std::string id,name,format;
    std::uint32_t data{},loop_anchor{},encoded_bytes{};
    std::uint16_t pre_loop{},loop_samples{};
    std::uint8_t format_control{};
};
struct Zone {
    std::string sample_id,evidence,source,control_evidence;
    std::uint8_t bank_msb{},bank_lsb{},program{},key_low{},key_high{},vel_low{},vel_high{},root_key{},element{};
    std::int16_t fine_tune{};
    std::uint16_t root_pitch{};
};
bool load_wave(const std::string& path,std::vector<std::uint8_t>& wave) {
    std::ifstream in(path,std::ios::binary); if(!in) return false;
    in.seekg(0,std::ios::end); const auto length=in.tellg(); if(length<0) return false;
    wave.resize(static_cast<std::size_t>(length)); in.seekg(0,std::ios::beg);
    if(!wave.empty()) in.read(reinterpret_cast<char*>(wave.data()),static_cast<std::streamsize>(wave.size()));
    return static_cast<bool>(in)||wave.empty();
}
bool load_samples(const std::string& path,std::unordered_map<std::string,Sample>& out) {
    std::ifstream in(path); if(!in) return false;
    std::string line;
    while(std::getline(in,line)) {
        if(line.empty()||line[0]=='#') continue;
        const auto f=split_pipe(line); if(f.size()!=11U) return false;
        std::uint64_t a{},len{},loop{},pre{},loops{},control{};
        if(!number(f[2],a)||!number(f[3],len)||!number(f[4],loop)||!number(f[5],pre)||
           !number(f[6],loops)||!number(f[8],control)||a>0xFFFFFFFFU||loop>0xFFFFFFFFU||
           len>0xFFFFFFFFU||pre>0xFFFFU||loops>0xFFFFU||control>0xFFU) return false;
        Sample s{f[0],f[1],f[7],static_cast<std::uint32_t>(a),static_cast<std::uint32_t>(loop),
            static_cast<std::uint32_t>(len),static_cast<std::uint16_t>(pre),
            static_cast<std::uint16_t>(loops),static_cast<std::uint8_t>(control)};
        if(!out.emplace(s.id,std::move(s)).second) return false;
    }
    return true;
}
bool load_zones(const std::string& path,std::vector<Zone>& out) {
    std::ifstream in(path); if(!in) return false;
    std::string line;
    while(std::getline(in,line)) {
        if(line.empty()||line[0]=='#') continue;
        const auto f=split_pipe(line); if(f.size()!=33U) return false;
        std::uint64_t n[10]{};
        std::int64_t fine{};
        for(std::size_t i=0;i<10;++i) {
            if(i==8) {
                try { std::size_t used=0; fine=std::stoll(f[i+1],&used,0); if(used!=f[i+1].size()) return false; }
                catch (...) { return false; }
            } else if(!number(f[i+1],n[i])) return false;
        }
        std::uint64_t element{}; if(!number(f[32],element)) return false;
        if(n[0]>127||n[1]>127||n[2]<1||n[2]>128||n[3]>127||n[4]>127||
           n[5]>127||n[6]>127||n[7]>127||fine<-32768||fine>32767||
           n[9]>65535||element>3||n[3]>n[4]||n[5]>n[6]) return false;
        Zone z;
        z.bank_msb=static_cast<std::uint8_t>(n[0]); z.bank_lsb=static_cast<std::uint8_t>(n[1]);
        z.program=static_cast<std::uint8_t>(n[2]); z.key_low=static_cast<std::uint8_t>(n[3]);
        z.key_high=static_cast<std::uint8_t>(n[4]); z.vel_low=static_cast<std::uint8_t>(n[5]);
        z.vel_high=static_cast<std::uint8_t>(n[6]); z.root_key=static_cast<std::uint8_t>(n[7]);
        z.fine_tune=static_cast<std::int16_t>(fine); z.root_pitch=static_cast<std::uint16_t>(n[9]);
        z.sample_id=f[11]; z.evidence=f[12]; z.source=f[13]; z.control_evidence=f[14];
        z.element=static_cast<std::uint8_t>(element); out.push_back(std::move(z));
    }
    return true;
}
const char* fmt(const std::string& f) {
    if(f=="compressed8") return "compressed8";
    if(f=="pcm12") return "pcm12";
    if(f=="pcm8") return "pcm8";
    if(f=="pcm16") return "pcm16";
    return "unknown";
}
}

int main(int argc,char** argv) {
    if(argc!=7) {
        std::cerr<<"Usage: qs300_voice_probe <bundle-dir> <bankMSB> <bankLSB> <program-1..128> <key-0..127> <velocity-1..127>\n";
        return 2;
    }
    std::uint64_t v[5]{};
    for(int i=0;i<5;++i) if(!number(argv[i+2],v[i])) { std::cerr<<"Invalid numeric selector\n"; return 2; }
    if(v[0]>127||v[1]>127||v[2]<1||v[2]>128||v[3]>127||v[4]<1||v[4]>127) {
        std::cerr<<"Selector outside MIDI/catalog bounds\n"; return 2;
    }
    const std::string root=argv[1];
    const auto validation=qs300::inspect_reference_bundle(root);
    if(!validation.ok) { std::cerr<<"Bundle validation failed: "<<validation.error<<'\n'; return 1; }
    std::vector<std::uint8_t> wave;
    std::unordered_map<std::string,Sample> samples;
    std::vector<Zone> zones;
    if(!load_wave(root+"/wave1.bin",wave)||!load_samples(root+"/samples.psv",samples)||!load_zones(root+"/voices.psv",zones)) {
        std::cerr<<"Could not load Wave ROM or parse sample/voice tables\n"; return 1;
    }
    std::vector<const Zone*> matches;
    for(const auto& z:zones) {
        if(z.bank_msb==v[0]&&z.bank_lsb==v[1]&&z.program==v[2]&&
           z.key_low<=v[3]&&v[3]<=z.key_high&&z.vel_low<=v[4]&&v[4]<=z.vel_high)
            matches.push_back(&z);
    }
    if(matches.empty()) {
        std::cout<<"No zone for bank "<<v[0]<<'/'<<v[1]<<", program "<<v[2]
                 <<", key "<<v[3]<<", velocity "<<v[4]<<"\n";
        return 0;
    }
    std::sort(matches.begin(),matches.end(),[](const Zone* a,const Zone* b) {
        if(a->element!=b->element) return a->element<b->element;
        return a->sample_id<b->sample_id;
    });
    std::cout<<"Community/reference voice selector "<<v[0]<<'/'<<v[1]<<" program "<<v[2]
             <<" | key "<<v[3]<<" | velocity "<<v[4]<<"\n";
    std::cout<<"Matched key/velocity zones: "<<matches.size()
             <<" (not a factory-authenticated bank map)\n";
    for(const auto* z:matches) {
        const auto it=samples.find(z->sample_id);
        if(it==samples.end()) { std::cerr<<"Missing sample id "<<z->sample_id<<'\n'; return 1; }
        const auto& s=it->second;
        std::cout<<"Element "<<static_cast<unsigned>(z->element+1U)<<" | keys "
                 <<static_cast<unsigned>(z->key_low)<<'-'<<static_cast<unsigned>(z->key_high)
                 <<" | velocity "<<static_cast<unsigned>(z->vel_low)<<'-'<<static_cast<unsigned>(z->vel_high)
                 <<" | root "<<static_cast<unsigned>(z->root_key)<<" | fine "<<z->fine_tune
                 <<" cents | rootPitchWord=0x"<<std::hex<<z->root_pitch<<std::dec<<'\n';
        std::cout<<"  "<<s.id<<" | "<<s.name<<" | "<<fmt(s.format)
                 <<" | data=0x"<<std::hex<<s.data<<" loop=0x"<<s.loop_anchor
                 <<" formatControl=0x"<<static_cast<unsigned>(s.format_control)<<std::dec<<'\n';
        std::cout<<"  source="<<z->source<<" | evidence="<<z->evidence
                 <<" | controls="<<z->control_evidence<<'\n';
        qs300::Swp00StreamConfig cfg;
        cfg.loop_anchor_address=s.loop_anchor; cfg.samples_before_loop=s.pre_loop;
        cfg.loop_samples=s.loop_samples; cfg.initial_phase=0x8000;
        cfg.pitch=0x0800; // diagnostic one-sample step, not the recovered voice pitch
        cfg.format=s.format_control;
        qs300::Swp00SampleStream stream(cfg); stream.key_on();
        std::cout<<"  decoded diagnostic samples:";
        for(int i=0;i<6;++i) {
            const auto decoded=stream.next(wave.data(),wave.size());
            if(!decoded) { std::cout<<" [FAULT "<<static_cast<int>(decoded.fault)<<"]"; break; }
            std::cout<<' '<<decoded.sample;
            if(decoded.ended) break;
        }
        std::cout<<'\n';
    }
    std::cout<<"Note: decoded values use diagnostic pitch 0x0800, not a recovered factory voice pitch. This is sample-stream inspection, not full MIDI audio output; pitch tuning, envelopes, filters, mixing and MEG are not emulated.\n";
    return 0;
}
