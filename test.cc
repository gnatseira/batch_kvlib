#include <iostream>
#include <vector>
#include <string>
#include <sstream>
#include <iomanip>
#include <chrono>

#include "kvssd_batch_api.h"

#define KV_NUM (1000000)
#define BATCH_SIZE (64)

int main() {
    char *device = "/dev/ng0n1";
    int fd, ret;
    struct io_uring ring;
    std::vector<std::string> keys;
    std::vector<std::string> values;

    fd = open_device(device);
    if (fd < 0) {
        std::cerr << "failed to open device" << std::endl;
        return -1;
    }

    ret = init_ring(ring);
    if (ret < 0) {
        std::cerr << "failed to init ring" << std::endl;
        return -1;
    }

    keys.resize(KV_NUM);
    values.resize(KV_NUM);

    for (int i = 0; i < KV_NUM; ++i) {
        std::ostringstream oss;
        oss << "user" << std::setw(12) << std::setfill('0') << i;
        keys[i] = oss.str();
    }

    for (int i = 0; i < KV_NUM; ++i) {
        values[i] = std::string(4096, 'B');
    }

    auto start1 = std::chrono::high_resolution_clock::now();
    unsigned completed = 0;
    while (completed < KV_NUM) {
        uint32_t remaining = KV_NUM - completed;
        uint32_t curr_batch_size = remaining < BATCH_SIZE ? remaining : BATCH_SIZE;
        std::vector<std::pair<std::string, std::string>> kvs;
        for (int i = 0; i < curr_batch_size; ++i) {
            kvs.emplace_back(keys[completed + i], values[completed + i]);
        }
        insert_kv_batch(fd, ring, kvs);
        completed += curr_batch_size;
    }
    auto end1 = std::chrono::high_resolution_clock::now();
    auto duration1 = std::chrono::duration_cast<std::chrono::milliseconds>(end1 - start1);
    std::cout << "insert cost " << duration1.count() << " ms" << std::endl;

    auto start2 = std::chrono::high_resolution_clock::now();
    completed = 0;
    while (completed < KV_NUM) {
        uint32_t remaining = KV_NUM - completed;
        uint32_t curr_batch_size = remaining < BATCH_SIZE ? remaining : BATCH_SIZE;
        std::vector<std::pair<std::string, std::string>> kvs;
        for (int i = 0; i < curr_batch_size; ++i) {
            kvs.emplace_back(keys[completed + i], values[completed + i]);
        }
        read_kv_batch(fd, ring, kvs);
        completed += curr_batch_size;
    }
    auto end2 = std::chrono::high_resolution_clock::now();
    auto duration2 = std::chrono::duration_cast<std::chrono::milliseconds>(end2 - start2);
    std::cout << "read cost " << duration2.count() << " ms" << std::endl;

    auto start3 = std::chrono::high_resolution_clock::now();
    completed = 0;
    while (completed < KV_NUM) {
        uint32_t remaining = KV_NUM - completed;
        uint32_t curr_batch_size = remaining < BATCH_SIZE ? remaining : BATCH_SIZE;
        std::vector<std::string> kvs;
        for (int i = 0; i < curr_batch_size; ++i) {
            kvs.emplace_back(keys[completed + i]);
        }
        delete_kv_batch(fd, ring, kvs);
        completed += curr_batch_size;
    }
    auto end3 = std::chrono::high_resolution_clock::now();
    auto duration3 = std::chrono::duration_cast<std::chrono::milliseconds>(end3 - start3);
    std::cout << "delete cost " << duration3.count() << " ms" << std::endl;

    return 0;
}
