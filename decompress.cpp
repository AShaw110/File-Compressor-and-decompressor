#include <fstream>
#include <iostream>
#include <vector>
#include <cstdint>
#include <string>
#include <windows.h>
#include "crc32.h"

namespace 
{
    struct DecodeNode 
    {
        int symbol;
        int left;
        int right;
    };

    struct BitReader 
    {
        std::ifstream& in_file;
        uint8_t buffer;
        int bit_count;

        BitReader(std::ifstream& in) : in_file(in), buffer(0), bit_count(0) {}

        int ReadBit() 
        {
            if (bit_count == 0) 
            {
                int c = in_file.get();
                if (c == EOF) return -1;
                buffer = static_cast<uint8_t>(c);
                bit_count = 8;
            }
            int bit = (buffer >> 7) & 1;
            buffer <<= 1;
            bit_count--;
            return bit;
        }

        int ReadBits(int count) 
        {
            int val = 0;
            for (int i = 0; i < count; i++) 
            {
                int bit = ReadBit();
                if (bit == -1) return val;
                val = (val << 1) | bit;
            }
            return val;
        }
    };

    std::vector<uint32_t> GetCanonicalCodes(const std::vector<int>& bit_lengths, int max_symbol) 
    {
        std::vector<int> bl_count(32, 0);
        for (int i = 0; i <= max_symbol; i++) 
        {
            if (bit_lengths[i] < 32) bl_count[bit_lengths[i]]++;
        }
        bl_count[0] = 0;

        std::vector<uint32_t> next_code(32, 0);
        uint32_t code = 0;
        for (int bits = 1; bits < 32; bits++) 
        {
            code = (code + bl_count[bits - 1]) << 1;
            next_code[bits] = code;
        }

        std::vector<uint32_t> canonical_codes(max_symbol + 1, 0);
        for (int n = 0; n <= max_symbol; n++) 
        {
            int len = bit_lengths[n];
            if (len != 0 && len < 32) 
            {
                canonical_codes[n] = next_code[len];
                next_code[len]++;
            }
        }
        return canonical_codes;
    }

    void BuildDecodeTree(const std::vector<int>& bit_lengths, int max_sym, std::vector<DecodeNode>& tree) 
    {
        std::vector<uint32_t> codes = GetCanonicalCodes(bit_lengths, max_sym);
        tree.push_back({-1, -1, -1});
        
        for (int i = 0; i <= max_sym; i++) 
        {
            if (bit_lengths[i] > 0) 
            {
                int node = 0;
                uint32_t code = codes[i];
                int len = bit_lengths[i];
                
                for (int b = len - 1; b >= 0; b--) 
                {
                    int bit = (code >> b) & 1;
                    if (bit == 0) 
                    {
                        if (tree[node].left == -1) 
                        {
                            tree[node].left = tree.size();
                            tree.push_back({-1, -1, -1});
                        }
                        node = tree[node].left;
                    } 
                    else 
                    {
                        if (tree[node].right == -1) 
                        {
                            tree[node].right = tree.size();
                            tree.push_back({-1, -1, -1});
                        }
                        node = tree[node].right;
                    }
                }
                tree[node].symbol = i;
            }
        }
    }
} 

void Decompress(std::string src_file_address)
{
    std::ifstream src_file(src_file_address, std::ios::binary);
    if (!src_file.is_open()) 
    {
        std::cout << "Unable to locate file! Check file name and address and retry.\n";
        return;
    } 

    uint8_t header_buffer[16];
    if (!src_file.read(reinterpret_cast<char*>(header_buffer), 16)) 
    {
        std::cout << "Invalid file size.\n";
        return;
    }

    if (header_buffer[0] != 'L' || header_buffer[1] != 'Z' || 
        header_buffer[2] != 'A' || header_buffer[3] != 'D') 
    {
        std::cout << "Invalid file format. Magic bytes do not match.\n";
        return;
    }

    uint64_t expected_size = 0;
    for (int i = 0; i < 8; i++) 
    {
        expected_size |= static_cast<uint64_t>(header_buffer[4 + i]) << (i * 8);
    }

    uint32_t expected_crc = 0;
    for (int i = 0; i < 4; i++) 
    {
        expected_crc |= static_cast<uint32_t>(header_buffer[12 + i]) << (i * 8);
    }

    std::string dest_file_address = src_file_address + ".decompressed";
    std::ofstream dest_file(dest_file_address, std::ios::binary);
    if (!dest_file.is_open()) 
    {
        std::cout << "Unable to create file! Please try again.\n";
        return;
    } 

    const int kLengthBase[29] = {3, 4, 5, 6, 7, 8, 9, 10, 11, 13, 15, 17, 19, 23, 27, 31, 35, 43, 51, 59, 67, 83, 99, 115, 131, 163, 195, 227, 258};
    const int kLengthExtra[29] = {0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 2, 2, 2, 2, 3, 3, 3, 3, 4, 4, 4, 4, 5, 5, 5, 5, 0};
    
    const int kDistBase[30] = {1, 2, 3, 4, 5, 7, 9, 13, 17, 25, 33, 49, 65, 97, 129, 193, 257, 385, 513, 769, 1025, 1537, 2049, 3073, 4097, 6145, 8193, 12289, 16385, 24577};
    const int kDistExtra[30] = {0, 0, 0, 0, 1, 1, 2, 2, 3, 3, 4, 4, 5, 5, 6, 6, 7, 7, 8, 8, 9, 9, 10, 10, 11, 11, 12, 12, 13, 13};

    uint32_t current_crc = 0;
    uint64_t total_size = 0;

    while (src_file.peek() != EOF) 
    {
        std::vector<uint8_t> ll_header(286);
        if (!src_file.read(reinterpret_cast<char*>(ll_header.data()), 286)) break;
        
        std::vector<uint8_t> dist_header(30);
        if (!src_file.read(reinterpret_cast<char*>(dist_header.data()), 30)) break;
        
        std::vector<int> ll_bit_lengths(286);
        for (int i = 0; i < 286; i++) ll_bit_lengths[i] = ll_header[i];
        
        std::vector<int> dist_bit_lengths(30);
        for (int i = 0; i < 30; i++) dist_bit_lengths[i] = dist_header[i];
        
        std::vector<DecodeNode> ll_tree;
        BuildDecodeTree(ll_bit_lengths, 285, ll_tree);
        
        std::vector<DecodeNode> dist_tree;
        BuildDecodeTree(dist_bit_lengths, 29, dist_tree);
        
        BitReader reader(src_file);
        std::vector<uint8_t> out_buffer;
        out_buffer.reserve(2 * 1024 * 1024);
        
        while (true) 
        {
            int node = 0;
            while (ll_tree[node].left != -1 || ll_tree[node].right != -1) 
            {
                int bit = reader.ReadBit();
                if (bit == -1) break;
                if (bit == 0) node = ll_tree[node].left;
                else node = ll_tree[node].right;
            }
            
            int symbol = ll_tree[node].symbol;
            if (symbol == -1) break; 
            
            if (symbol < 256) 
            {
                out_buffer.push_back(static_cast<uint8_t>(symbol));
            } 
            else if (symbol == 256) 
            {
                break;
            } 
            else 
            {
                int len_idx = symbol - 257;
                int length = kLengthBase[len_idx];
                int extra_len_bits = kLengthExtra[len_idx];
                
                if (extra_len_bits > 0) 
                {
                    int extra = reader.ReadBits(extra_len_bits);
                    if (extra == -1) break;
                    length += extra;
                }
                
                int dist_node = 0;
                while (dist_tree[dist_node].left != -1 || dist_tree[dist_node].right != -1) 
                {
                    int bit = reader.ReadBit();
                    if (bit == -1) break;
                    if (bit == 0) dist_node = dist_tree[dist_node].left;
                    else dist_node = dist_tree[dist_node].right;
                }
                
                int dist_sym = dist_tree[dist_node].symbol;
                if (dist_sym == -1) break; 

                int dist = kDistBase[dist_sym];
                int extra_dist_bits = kDistExtra[dist_sym];
                
                if (extra_dist_bits > 0) 
                {
                    int extra = reader.ReadBits(extra_dist_bits);
                    if (extra == -1) break;
                    dist += extra;
                }
                
                int out_size = out_buffer.size();
                for (int k = 0; k < length; k++) 
                {
                    int src_idx = out_size - dist + k;
                    if (src_idx < 0 || src_idx >= out_buffer.size()) 
                    {
                        out_buffer.push_back(0); 
                    } 
                    else 
                    {
                        out_buffer.push_back(out_buffer[src_idx]);
                    }
                }
            }
        }

        current_crc = CalculateCRC32(out_buffer, current_crc);
        total_size += out_buffer.size();
        dest_file.write(reinterpret_cast<char*>(out_buffer.data()), out_buffer.size());
    }

    src_file.close();
    dest_file.close();
}