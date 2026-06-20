#ifndef CRC32_H
#define CRC32_H

#include <cstdint>
#include <vector>

inline uint32_t CalculateCRC32(const std::vector<uint8_t>& data, uint32_t crc = 0) 
{
    static uint32_t table[256];
    static bool initialized = false;
    
    if (!initialized) 
    {
        for (uint32_t i = 0; i < 256; i++) 
        {
            uint32_t c = i;
            for (int j = 0; j < 8; j++) 
            {
                c = (c & 1) ? (0xEDB88320 ^ (c >> 1)) : (c >> 1);
            }
            table[i] = c;
        }
        initialized = true;
    }
    
    crc = ~crc;
    for (uint8_t byte : data) 
    {
        crc = table[(crc ^ byte) & 0xFF] ^ (crc >> 8);
    }
    return ~crc;
}

#endif