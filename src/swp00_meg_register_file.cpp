#include "qs300/swp00_meg_register_file.hpp"
namespace qs300 {
namespace {
void write_word_byte(std::uint16_t& word,std::uint16_t address,std::uint8_t value) noexcept {
    if((address&1U)==0U)
        word=static_cast<std::uint16_t>((word&0x00FFU)|(static_cast<std::uint16_t>(value)<<8U));
    else
        word=static_cast<std::uint16_t>((word&0xFF00U)|static_cast<std::uint16_t>(value));
}
std::uint8_t read_word_byte(std::uint16_t word,std::uint16_t address) noexcept {
    return (address&1U)==0U ? static_cast<std::uint8_t>(word>>8U) : static_cast<std::uint8_t>(word&0xFFU);
}
}
bool Swp00MegRegisterFile::write_byte(std::uint16_t address,std::uint8_t value) noexcept {
    if(address==kControlRegister){m_meg_control=value;return true;}
    if(address>=kOffsetBase&&address<=kOffsetEnd){
        const auto i=static_cast<std::size_t>((address-kOffsetBase)>>1U);
        if(i>=m_offsets.size())return false;
        write_word_byte(m_offsets[i],address,value);return true;
    }
    if(address>=kConstantBase&&address<=kConstantEnd){
        const auto i=static_cast<std::size_t>((address-kConstantBase)>>1U);
        if(i>=m_constants.size())return false;
        write_word_byte(m_constants[i],address,value);return true;
    }
    return false;
}
bool Swp00MegRegisterFile::read_byte(std::uint16_t address,std::uint8_t& value) const noexcept {
    if(address==kControlRegister){value=m_meg_control;return true;}
    if(address>=kOffsetBase&&address<=kOffsetEnd){
        const auto i=static_cast<std::size_t>((address-kOffsetBase)>>1U);
        if(i>=m_offsets.size())return false;
        value=read_word_byte(m_offsets[i],address);return true;
    }
    if(address>=kConstantBase&&address<=kConstantEnd){
        const auto i=static_cast<std::size_t>((address-kConstantBase)>>1U);
        if(i>=m_constants.size())return false;
        value=read_word_byte(m_constants[i],address);return true;
    }
    return false;
}
bool Swp00MegRegisterFile::read_offset_word(std::size_t index,
                                                std::uint16_t& value) const noexcept {
    if (index >= m_offsets.size())
        return false;
    value = m_offsets[index];
    return true;
}

bool Swp00MegRegisterFile::read_constant_word(std::size_t index,
                                              std::uint16_t& value) const noexcept {
    if (index >= m_constants.size())
        return false;
    value = m_constants[index];
    return true;
}
void Swp00MegRegisterFile::reset() noexcept {
    m_offsets.fill(0U);m_constants.fill(0U);m_meg_control=0U;
}
void Swp00MegRegisterFile::load_words(
    const std::array<std::uint16_t,kOffsetRegisterCount>& offsets,
    const std::array<std::uint16_t,kConstantRegisterCount>& constants,
    std::uint8_t meg_control) noexcept {
    m_offsets = offsets;
    m_constants = constants;
    m_meg_control = meg_control;
}
} // namespace qs300
