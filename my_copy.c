#define _GNU_SOURCE
#include <unistd.h>
#include <fcntl.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <errno.h>
#include <stdlib.h>

#define BUF_SIZE 4096

/* * write_all: Ensures all bytes are written even if partial writes occur.
 * Returns count on success, -1 on error.
 * Uses write() system call which returns the number of bytes written.
 */
ssize_t write_all(int fd, const void *buf, size_t count) {
    const char *p = (const char*)buf;
    size_t remaining = count;
    while (remaining > 0) {
        ssize_t w = write(fd, p, remaining);
        if (w < 0) {
            if (errno == EINTR) continue; // Retry if interrupted by signal
            return -1;
        }
        p += w;
        remaining -= (size_t)w;
    }
    return (ssize_t)count;
}

/* Simple strlen implementation to avoid using string.h library functions */
size_t my_strlen(const char *s) {
    const char *p = s;
    while (*p) ++p;
    return (size_t)(p - s);
}

/* Prints error messages to STDERR_FILENO using system calls */
void print_error(const char *msg) {
    write_all(STDERR_FILENO, "Error: ", 7);
    write_all(STDERR_FILENO, msg, my_strlen(msg));
    write_all(STDERR_FILENO, "\n", 1);
}

/* * ask_overwrite: Reads user input from STDIN to check for 'y' or 'n'.
 * Returns 1 for yes, 0 for no.
 * Uses read() system call which returns bytes read or 0 for EOF.
 */
int ask_overwrite(const char *dest) {
    char buf[32];
    write_all(STDOUT_FILENO, "File exists. Overwrite? (y/n): ", 31);

    while (1) {
        ssize_t r = read(STDIN_FILENO, buf, sizeof(buf));
        if (r <= 0) return 0; // Failure or EOF defaults to 'No'

        for (ssize_t i = 0; i < r; ++i) {
            char c = buf[i];
            if (c == 'y' || c == 'Y') return 1;
            if (c == 'n' || c == 'N') {
                write_all(STDOUT_FILENO, "Cancelled.\n", 11);
                return 0;
            }
            if (c == '\n' || c == ' ' || c == '\t' || c == '\r') continue;
            break;
        }
        write_all(STDOUT_FILENO, "Enter 'y' or 'n': ", 18);
    }
}

int main(int argc, char *argv[]) {
    /* Validate that exactly two arguments (source and destination) are provided */
    if (argc != 3) {
        write_all(STDERR_FILENO, "Usage: ./my_copy <src> <dst>\n", 29);
        exit(EXIT_FAILURE);
    }

    const char *src_path = argv[1];
    const char *dst_path = argv[2];
    struct stat st;

    /* Use stat() system call to check if the destination file already exists */
    int dst_exists = (stat(dst_path, &st) == 0);
    if (dst_exists && !ask_overwrite(dst_path)) exit(EXIT_SUCCESS);

    /* Open source file in Read-Only mode using O_RDONLY flag */
    int fd_src = open(src_path, O_RDONLY);
    if (fd_src < 0) {
        print_error("Failed to open source file");
        exit(EXIT_FAILURE);
    }

    /* * Open destination file. 
     * Flags: O_WRONLY (Write only), O_CREAT (Create if missing).
     * O_TRUNC (Empty existing file) or O_EXCL (Fail if exists and not expected).
     * Mode 0644: rw-r--r-- permissions.
     */
    int flags = O_WRONLY | O_CREAT | (dst_exists ? O_TRUNC : O_EXCL);
    int fd_dst = open(dst_path, flags, 0644);
    if (fd_dst < 0) {
        print_error("Failed to open destination file");
        close(fd_src);
        exit(EXIT_FAILURE);
    }

    char buffer[BUF_SIZE]; // 4KB Buffer on stack for efficiency
    ssize_t n_read;

    /* * Core copy loop: Read from source into buffer and write to destination.
     * read() returns number of bytes read, 0 at end of file (EOF).
     */
    while ((n_read = read(fd_src, buffer, BUF_SIZE)) > 0) {
        if (write_all(fd_dst, buffer, (size_t)n_read) < 0) {
            print_error("Write failed");
            close(fd_src);
            close(fd_dst);
            exit(EXIT_FAILURE);
        }
    }

    /* Handle potential read errors */
    if (n_read < 0) print_error("Read failed");

    /* Close file descriptors using close() system call */
    close(fd_src);
    close(fd_dst);

    if (n_read == 0) write_all(STDOUT_FILENO, "Success.\n", 9);

    return (n_read == 0) ? 0 : 1;
}