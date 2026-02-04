#include "kvssd_batch_api.h"
#include <iostream>
#include <sys/ioctl.h>
#include <fcntl.h>
#include <unistd.h>
#include <liburing.h>
#include <cassert>
#include <cstring>

#define NVME_URING_CMD_IO       _IOWR('N', 0x80, struct nvme_uring_cmd)
#define NVME_URING_CMD_IO_VEC   _IOWR('N', 0x81, struct nvme_uring_cmd)
#define NVME_URING_CMD_ADMIN    _IOWR('N', 0x82, struct nvme_uring_cmd)
#define NVME_URING_CMD_ADMIN_VEC _IOWR('N', 0x83, struct nvme_uring_cmd)

int open_device(char *device) {
    int fd = open(device, O_RDWR);
    if (fd < 0) {
        std::cerr << "fail to open device" << std::endl;
        return -1;
    }
    return fd;
}

void close_device(int fd) {
    close(fd);
}

int init_ring(struct io_uring &ring) {
    if (io_uring_queue_init(256, &ring, IORING_SETUP_SQE128 | IORING_SETUP_CQE32) != 0) {
        fprintf(stderr, "io_uring initialization failed\n");
        return -1;
    }
    return 0;
}

void destroy_ring(struct io_uring &ring) {
    io_uring_queue_exit(&ring);
}

struct nvme_uring_cmd {
        __u8    opcode;
        __u8    flags;
        __u16   rsvd1;
        __u32   nsid;
        __u32   cdw2;
        __u32   cdw3;
        __u64   metadata;
        __u64   addr;
        __u32   metadata_len;
        __u32   data_len;
        __u32   cdw10;
        __u32   cdw11;
        __u32   cdw12;
        __u32   cdw13;
        __u32   cdw14;
        __u32   cdw15;
        __u32   timeout_ms;
        __u32   rsvd2;
};

static void io_uring_prep_nvme_passthru(struct io_uring_sqe *sqe, int fd, struct nvme_uring_cmd* cmd) {
    //memset(sqe, 0, sizeof(struct io_uring_sqe));
    //printf("hello seq %p\n", sqe);
    sqe->opcode = IORING_OP_URING_CMD;
    //printf("hello\n");
    sqe->cmd_op = NVME_URING_CMD_IO;
    //printf("hello\n");
    sqe->fd = fd;
    //printf("hello\n");
    memcpy(sqe->cmd, cmd, sizeof(struct nvme_uring_cmd));
}

static void copy_string_to_u32s(const char *str, uint32_t *n1, uint32_t *n2, uint32_t *n3, uint32_t *n4) {
    size_t str_len = strlen(str);
    assert(str_len == 16);
    memcpy(n1, str, 4); 
    memcpy(n2, str + 4, 4); 
    memcpy(n3, str + 8, 4); 
    memcpy(n4, str + 12, 4); 
}

static void construct_nvme_uring_cmd(struct nvme_uring_cmd &cmd, uint32_t opcode, uint32_t rsvd2, uint32_t rsvd3, uint32_t cdw14, uint32_t cdw15, void *buffer, uint32_t data_len) {
    cmd.opcode = opcode;
    cmd.flags = 0;
    cmd.nsid = 1;
    cmd.cdw2 = rsvd2;
    cmd.cdw3 = rsvd3;
    cmd.metadata = 0;
    cmd.addr = reinterpret_cast<__u64>(buffer);
    cmd.metadata_len = 0;
    cmd.data_len = static_cast<__u32>(data_len);
    cmd.cdw10 = 0x1000;
    cmd.cdw11 = 0x10;
    cmd.cdw14 = cdw14;
    cmd.cdw15 = cdw15;
    cmd.timeout_ms = 0;
}

int insert_kv_batch(int fd, struct io_uring &ring, std::vector<std::pair<std::string, std::string>> &kvs) {
    const size_t data_len = 4096;
    size_t kvs_num = kvs.size();
    void *buffers[kvs_num];
    struct nvme_uring_cmd cmds[kvs_num];
    for (int j = 0; j < kvs_num; ++j) {
        if (posix_memalign(&buffers[j], 4096, 4096)) {
            std::cerr << "buffer allocate failed" << " j " << j << std::endl;
            return -1;
        }
        memset(buffers[j], 0, 4096);
        memcpy(buffers[j], kvs[j].second.c_str(), sizeof(kvs[j].second));

        uint32_t opcode = 0x01;
        uint32_t rsvd2, rsvd3, cdw14, cdw15;
        copy_string_to_u32s(kvs[j].first.c_str(), &rsvd2, &rsvd3, &cdw14, &cdw15);

        struct nvme_uring_cmd cmd = {};
        construct_nvme_uring_cmd(cmd, opcode, rsvd2, rsvd3, cdw14, cdw15, buffers[j], data_len);
        memcpy(&cmds[j], &cmd, sizeof(cmd));

        int sq_space = io_uring_sq_space_left(&ring);
        if (sq_space < kvs_num) {
            std::cerr << "no adequate sqe" << std::endl;
            std::cout << "sq space" << sq_space << std::endl;
            return -1;
        }
        struct io_uring_sqe *sqe = io_uring_get_sqe(&ring);
        if (!sqe) {
            printf("Failed to get iouring sqe\n");
            return -1;
        }
        io_uring_prep_nvme_passthru(sqe, fd, &cmds[j]);
    }

    io_uring_submit(&ring);

    //printf("wait cqe\n");
    struct io_uring_cqe *cqes[kvs_num];
    for (int j = 0; j < kvs_num; ++j) {
        io_uring_wait_cqe(&ring, &cqes[j]);
        if (cqes[j]->res != 0) {
            fprintf(stderr, "cqe error\n");
        }
        io_uring_cqe_seen(&ring, cqes[j]);
        //free(buffers[j]);
    }

    for (int j = 0; j < kvs_num; ++j) {
        free(buffers[j]);
    }

    return 0;
}

int update_kv_batch(int fd, struct io_uring &ring, std::vector<std::pair<std::string, std::string>> &kvs) {
    return insert_kv_batch(fd, ring, kvs);
}

int read_kv_batch(int fd, struct io_uring &ring, std::vector<std::pair<std::string, std::string>> &kvs) {
    const size_t data_len = 4096;
    size_t kvs_num = kvs.size();
    void *buffers[kvs_num];
    struct nvme_uring_cmd cmds[kvs_num];
    for (int j = 0; j < kvs_num; ++j) {
        if (posix_memalign(&buffers[j], 4096, 4096)) {
            std::cerr << "buffer allocate failed" << " j " << j << std::endl;
            return -1;
        }
        memset(buffers[j], 0, 4096);

        uint32_t opcode = 0x02;
        uint32_t rsvd2, rsvd3, cdw14, cdw15;
        copy_string_to_u32s(kvs[j].first.c_str(), &rsvd2, &rsvd3, &cdw14, &cdw15);

        struct nvme_uring_cmd cmd = {};
        construct_nvme_uring_cmd(cmd, opcode, rsvd2, rsvd3, cdw14, cdw15, buffers[j], data_len);
        memcpy(&cmds[j], &cmd, sizeof(cmd));

        int sq_space = io_uring_sq_space_left(&ring);
        if (sq_space < kvs_num) {
            std::cerr << "no adequate sqe" << std::endl;
            return -1;
        }
        struct io_uring_sqe *sqe = io_uring_get_sqe(&ring);
        if (!sqe) {
            printf("Failed to get iouring sqe\n");
            return -1;
        }
        io_uring_prep_nvme_passthru(sqe, fd, &cmds[j]);
    }

    io_uring_submit(&ring);

    //printf("wait cqe\n");
    struct io_uring_cqe *cqes[kvs_num];
    for (int j = 0; j < kvs_num; ++j) {
        io_uring_wait_cqe(&ring, &cqes[j]);
        if (cqes[j]->res != 0) {
            fprintf(stderr, "cqe error\n");
        }
        io_uring_cqe_seen(&ring, cqes[j]);
        //free(buffers[j]);
    }

    for (int j = 0; j < kvs_num; ++j) {
        free(buffers[j]);
    }

    return 0;
}

int delete_kv_batch(int fd, struct io_uring &ring, std::vector<std::string> &keys) {
    const size_t data_len = 4096;
    size_t key_num = keys.size();
    void *buffers[key_num];
    struct nvme_uring_cmd cmds[key_num];
    for (int j = 0; j < key_num; ++j) {
        if (posix_memalign(&buffers[j], 4096, 4096)) {
            std::cerr << "buffer allocate failed" << " j " << j << std::endl;
            return -1;
        }
        memset(buffers[j], 0, 4096);

        uint32_t opcode = 0x10;
        uint32_t rsvd2, rsvd3, cdw14, cdw15;
        copy_string_to_u32s(keys[j].c_str(), &rsvd2, &rsvd3, &cdw14, &cdw15);

        struct nvme_uring_cmd cmd = {};
        construct_nvme_uring_cmd(cmd, opcode, rsvd2, rsvd3, cdw14, cdw15, NULL, 0);
        memcpy(&cmds[j], &cmd, sizeof(cmd));

        int sq_space = io_uring_sq_space_left(&ring);
        if (sq_space < key_num) {
            std::cerr << "no adequate sqe" << std::endl;
            return -1;
        }
        struct io_uring_sqe *sqe = io_uring_get_sqe(&ring);
        if (!sqe) {
            printf("Failed to get iouring sqe\n");
            return -1;
        }
        io_uring_prep_nvme_passthru(sqe, fd, &cmds[j]);
    }

    io_uring_submit(&ring);

    //printf("wait cqe\n");
    struct io_uring_cqe *cqes[key_num];
    for (int j = 0; j < key_num; ++j) {
        io_uring_wait_cqe(&ring, &cqes[j]);
        if (cqes[j]->res != 0) {
            fprintf(stderr, "cqe error\n");
        }
        io_uring_cqe_seen(&ring, cqes[j]);
        //free(buffers[j]);
    }

    for (int j = 0; j < key_num; ++j) {
        free(buffers[j]);
    }

    return 0;
}

int scan_kv(int fd, std::vector<std::pair<std::string, std::string>> &kvs) {
    std::cerr << "not supported" << std::endl;
    return -1;
}
