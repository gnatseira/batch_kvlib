#include <iostream>
#include <string>
#include <vector>
#include <utility>
#include <liburing.h>

int open_device(char *device);

void close_device(int fd);

int init_ring(struct io_uring &ring);

void destroy_ring(struct io_uring &ring);

int insert_kv_batch(int fd, struct io_uring &ring, std::vector<std::pair<std::string, std::string>> &kvs);

int update_kv_batch(int fd, struct io_uring &ring, std::vector<std::pair<std::string, std::string>> &kvs);

int read_kv_batch(int fd, struct io_uring &ring, std::vector<std::pair<std::string, std::string>> &kvs);

int delete_kv_batch(int fd, struct io_uring &ring, std::vector<std::string> &keys);

int scan_kv(int fd, struct io_uring &ring, std::vector<std::pair<std::string, std::string>> &kvs);