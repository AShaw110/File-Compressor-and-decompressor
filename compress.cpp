#include <fstream>
#include <iostream>
#include <vector>
#include <cstdint>
#include <string>
#include <queue>
#include <future>
#include <thread>
#include "crc32.h"

namespace 
{
    struct Token 
    {
        uint16_t distance; 
        uint16_t length;   
    };

    struct HuffmanNode 
    {
        int symbol;
        int freq;
        int left;
        int right;
    };

    struct BitWriter 
    {
        std::vector<uint8_t>& out_buffer;
        uint8_t buffer;
        int bit_count;

        BitWriter(std::vector<uint8_t>& out) : out_buffer(out), buffer(0), bit_count(0) {}

        void WriteBits(uint32_t val, int count) 
        {
            for (int i = count - 1; i >= 0; i--) 
            {
                buffer = (buffer << 1) | ((val >> i) & 1);
                bit_count++;
                if (bit_count == 8) 
                {
                    out_buffer.push_back(buffer);
                    buffer = 0;
                    bit_count = 0;
                }
            }
        }

        void Flush() 
        {
            if (bit_count > 0) 
            {
                buffer <<= (8 - bit_count);
                out_buffer.push_back(buffer);
                bit_count = 0;
            }
        }
    };

    int GetLengthSymbol(int length, int& extra_bits, int& extra_bits_val) 
    {
        if (length <= 10) 
        {
            extra_bits = 0; 
            extra_bits_val = 0; 
            return 257 + length - 3;
        }
        if (length == 258) 
        {
            extra_bits = 0; 
            extra_bits_val = 0; 
            return 285;
        }
        
        const int kLengthBase[29] = {3, 4, 5, 6, 7, 8, 9, 10, 11, 13, 15, 17, 19, 23, 27, 31, 35, 43, 51, 59, 67, 83, 99, 115, 131, 163, 195, 227, 258};
        const int kLengthExtra[29] = {0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 2, 2, 2, 2, 3, 3, 3, 3, 4, 4, 4, 4, 5, 5, 5, 5, 0};
        
        for (int i = 27; i >= 8; i--) 
        {
            if (length >= kLengthBase[i]) 
            {
                extra_bits = kLengthExtra[i];
                extra_bits_val = length - kLengthBase[i];
                return 257 + i;
            }
        }
        return 257; 
    }

    int GetDistanceSymbol(int dist, int& extra_bits, int& extra_bits_val) 
    {
        const int kDistBase[30] = {1, 2, 3, 4, 5, 7, 9, 13, 17, 25, 33, 49, 65, 97, 129, 193, 257, 385, 513, 769, 1025, 1537, 2049, 3073, 4097, 6145, 8193, 12289, 16385, 24577};
        const int kDistExtra[30] = {0, 0, 0, 0, 1, 1, 2, 2, 3, 3, 4, 4, 5, 5, 6, 6, 7, 7, 8, 8, 9, 9, 10, 10, 11, 11, 12, 12, 13, 13};
        
        for (int i = 29; i >= 0; i--) 
        {
            if (dist >= kDistBase[i]) 
            {
                extra_bits = kDistExtra[i];
                extra_bits_val = dist - kDistBase[i];
                return i;
            }
        }
        return 0;
    }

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

    std::vector<uint8_t> CompressChunk(std::vector<uint8_t> buffer)
    {
        const int kWindowSize = 32768;
        const int kMinMatch = 3;
        const int kMaxMatch = 258;
        const int kMaxChain = 256;

        std::vector<int> head(kWindowSize, -1);
        std::vector<int> prev(kWindowSize, -1);
        std::vector<Token> lz77_output;

        int n = buffer.size();
        int i = 0;

        auto GetHash = [&](int pos) -> uint32_t 
        {
            uint32_t h = (static_cast<uint32_t>(buffer[pos]) << 16) | 
                         (static_cast<uint32_t>(buffer[pos + 1]) << 8) | 
                         static_cast<uint32_t>(buffer[pos + 2]);
            h = (h ^ (h >> 16)) * 0x45d9f3b;
            h = (h ^ (h >> 13)) * 0x45d9f3b;
            return h & (kWindowSize - 1);
        };

        while (i < n) 
        {
            int match_idx = -1;
            int hash = 0;
            
            if (i + 2 < n) 
            {
                hash = GetHash(i);
                match_idx = head[hash];
                prev[i & (kWindowSize - 1)] = match_idx;
                head[hash] = i;
            }

            int best_len = kMinMatch - 1;
            int best_dist = 0;

            if (match_idx != -1 && i + 2 < n) 
            {
                int limit = (i > kWindowSize) ? (i - kWindowSize) : 0;
                int chain_len = kMaxChain;
                int curr_match = match_idx;

                while (curr_match >= limit && chain_len > 0 && curr_match != -1) 
                {
                    int len = 0;
                    while (len < kMaxMatch && i + len < n && buffer[i + len] == buffer[curr_match + len]) 
                    {
                        len++;
                    }

                    if (len > best_len) 
                    {
                        best_len = len;
                        best_dist = i - curr_match;
                        if (best_len == kMaxMatch) break;
                    }

                    curr_match = prev[curr_match & (kWindowSize - 1)];
                    chain_len--;
                }
            }

            if (best_len >= kMinMatch) 
            {
                lz77_output.push_back({static_cast<uint16_t>(best_dist), static_cast<uint16_t>(best_len)});
                
                for (int k = 1; k < best_len; k++) 
                {
                    i++;
                    if (i + 2 < n) 
                    {
                        hash = GetHash(i);
                        prev[i & (kWindowSize - 1)] = head[hash];
                        head[hash] = i;
                    }
                }
                i++;
            } 
            else 
            {
                lz77_output.push_back({0, buffer[i]});
                i++;
            }
        }

        lz77_output.push_back({0, 256});

        std::vector<int> lit_len_freq(286, 0);
        std::vector<int> dist_freq(30, 0);

        for (const auto& t : lz77_output) 
        {
            if (t.distance == 0) 
            {
                lit_len_freq[t.length]++;
            } 
            else 
            {
                int ext_bits, ext_val;
                lit_len_freq[GetLengthSymbol(t.length, ext_bits, ext_val)]++;
                dist_freq[GetDistanceSymbol(t.distance, ext_bits, ext_val)]++;
            }
        }

        auto BuildBitLengths = [](const std::vector<int>& freq, int max_sym) 
        {
            std::vector<HuffmanNode> tree;
            std::priority_queue<std::pair<int, int>, std::vector<std::pair<int, int>>, std::greater<std::pair<int, int>>> pq;

            for (int i = 0; i <= max_sym; i++) 
            {
                if (freq[i] > 0) 
                {
                    tree.push_back({i, freq[i], -1, -1});
                    pq.push({freq[i], static_cast<int>(tree.size()) - 1});
                }
            }

            if (pq.empty()) return std::vector<int>(max_sym + 1, 0);
            if (pq.size() == 1) 
            {
                std::vector<int> bl(max_sym + 1, 0);
                bl[tree[pq.top().second].symbol] = 1;
                return bl;
            }

            while (pq.size() > 1) 
            {
                int left_idx = pq.top().second; pq.pop();
                int right_idx = pq.top().second; pq.pop();
                int parent_freq = tree[left_idx].freq + tree[right_idx].freq;
                
                tree.push_back({-1, parent_freq, left_idx, right_idx});
                pq.push({parent_freq, static_cast<int>(tree.size()) - 1});
            }

            std::vector<int> bit_lengths(max_sym + 1, 0);
            std::vector<std::pair<int, int>> stack;
            stack.push_back({pq.top().second, 0});

            while (!stack.empty()) 
            {
                auto current = stack.back();
                stack.pop_back();
                
                int idx = current.first;
                int depth = current.second;

                if (tree[idx].symbol != -1) 
                {
                    bit_lengths[tree[idx].symbol] = depth;
                } 
                else 
                {
                    stack.push_back({tree[idx].left, depth + 1});
                    stack.push_back({tree[idx].right, depth + 1});
                }
            }
            return bit_lengths;
        };

        std::vector<int> ll_bit_lengths = BuildBitLengths(lit_len_freq, 285);
        std::vector<int> dist_bit_lengths = BuildBitLengths(dist_freq, 29);

        std::vector<uint32_t> ll_codes = GetCanonicalCodes(ll_bit_lengths, 285);
        std::vector<uint32_t> dist_codes = GetCanonicalCodes(dist_bit_lengths, 29);

        std::vector<uint8_t> output_data;
        output_data.reserve(buffer.size() / 2);

        std::vector<uint8_t> ll_header(286);
        for (int i = 0; i <= 285; i++) ll_header[i] = static_cast<uint8_t>(ll_bit_lengths[i]);
        output_data.insert(output_data.end(), ll_header.begin(), ll_header.end());

        std::vector<uint8_t> dist_header(30);
        for (int i = 0; i <= 29; i++) dist_header[i] = static_cast<uint8_t>(dist_bit_lengths[i]);
        output_data.insert(output_data.end(), dist_header.begin(), dist_header.end());

        BitWriter writer(output_data);

        for (const auto& t : lz77_output) 
        {
            if (t.distance == 0) 
            {
                writer.WriteBits(ll_codes[t.length], ll_bit_lengths[t.length]);
            } 
            else 
            {
                int ext_bits, ext_val;
                int length_sym = GetLengthSymbol(t.length, ext_bits, ext_val);
                writer.WriteBits(ll_codes[length_sym], ll_bit_lengths[length_sym]);
                if (ext_bits > 0) 
                {
                    writer.WriteBits(ext_val, ext_bits);
                }

                int dist_sym = GetDistanceSymbol(t.distance, ext_bits, ext_val);
                writer.WriteBits(dist_codes[dist_sym], dist_bit_lengths[dist_sym]);
                if (ext_bits > 0) 
                {
                    writer.WriteBits(ext_val, ext_bits);
                }
            }
        }

        writer.Flush();
        return output_data;
    }
} 

void Compress(std::string src_file_address)
{
    std::ifstream src_file;
    src_file.open(src_file_address, std::ios::binary);
    if (!src_file.is_open()) 
    {
        std::cout << "Unable to locate file! Check file name and address and retry.\n";
        return;
    } 

    std::string dest_file_address = src_file_address + ".bin";
    std::ofstream dest_file;
    dest_file.open(dest_file_address, std::ios::binary);
    if (!dest_file.is_open()) 
    {
        std::cout << "Unable to create file! Please try again.\n";
        return;
    } 

    uint8_t header_buffer[16] = {0};
    dest_file.write(reinterpret_cast<char*>(header_buffer), 16);

    const size_t kChunkSize = 2 * 1024 * 1024;
    
    uint32_t current_crc = 0;
    uint64_t total_size = 0;

    unsigned int max_threads = std::thread::hardware_concurrency();
    if (max_threads == 0) max_threads = 4;
    
    std::vector<std::future<std::vector<uint8_t>>> futures;

    while (src_file) 
    {
        std::vector<uint8_t> buffer(kChunkSize);
        src_file.read(reinterpret_cast<char*>(buffer.data()), kChunkSize);
        std::streamsize bytes_read = src_file.gcount();
        
        if (bytes_read > 0) 
        {
            buffer.resize(bytes_read);
            current_crc = CalculateCRC32(buffer, current_crc);
            total_size += bytes_read;
            
            futures.push_back(std::async(std::launch::async, CompressChunk, std::move(buffer)));

            if (futures.size() >= max_threads) 
            {
                for (auto& fut : futures) 
                {
                    std::vector<uint8_t> compressed_chunk = fut.get();
                    dest_file.write(reinterpret_cast<const char*>(compressed_chunk.data()), compressed_chunk.size());
                }
                futures.clear();
            }
        }
    }

    for (auto& fut : futures) 
    {
        std::vector<uint8_t> compressed_chunk = fut.get();
        dest_file.write(reinterpret_cast<const char*>(compressed_chunk.data()), compressed_chunk.size());
    }

    header_buffer[0] = 'L'; header_buffer[1] = 'Z'; 
    header_buffer[2] = 'A'; header_buffer[3] = 'D';

    for (int i = 0; i < 8; i++) 
    {
        header_buffer[4 + i] = static_cast<uint8_t>((total_size >> (i * 8)) & 0xFF);
    }
    
    for (int i = 0; i < 4; i++) 
    {
        header_buffer[12 + i] = static_cast<uint8_t>((current_crc >> (i * 8)) & 0xFF);
    }

    dest_file.seekp(0);
    dest_file.write(reinterpret_cast<char*>(header_buffer), 16);

    src_file.close();
    dest_file.close();
}