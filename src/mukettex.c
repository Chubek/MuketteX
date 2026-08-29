#define _POSIX_C_SOURCE 200809L

#include "mukettex.h"

#include <errno.h>
#include <locale.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static void
usage(FILE *out)
{
    fputs("usage: mukettex [-p] [-w width] [file|pattern|-]...\n"
          "       mukettex -h\n", out);
}

static int
read_stream(FILE *stream, char **buffer, size_t *length)
{
    size_t used = 0, capacity = 8192, count;
    char *data = malloc(capacity + 1);
    char *grown;

    if (data == NULL)
        return -1;
    for (;;) {
        if (used == capacity) {
            if (capacity > SIZE_MAX / 2) {
                free(data);
                errno = EOVERFLOW;
                return -1;
            }
            capacity *= 2;
            grown = realloc(data, capacity + 1);
            if (grown == NULL) {
                free(data);
                return -1;
            }
            data = grown;
        }
        count = fread(data + used, 1, capacity - used, stream);
        used += count;
        if (count == 0) {
            if (ferror(stream)) {
                free(data);
                return -1;
            }
            break;
        }
    }
    data[used] = '\0';
    *buffer = data;
    *length = used;
    return 0;
}

static int
append_buffer(char **buffer, size_t *length, size_t *capacity,
              const char *data, size_t data_length)
{
    size_t needed;
    char *grown;

    if (data_length > SIZE_MAX - *length - 1) {
        errno = EOVERFLOW;
        return -1;
    }
    needed = *length + data_length + 1;
    if (needed > *capacity) {
        size_t next = *capacity;
        while (next < needed) {
            if (next > SIZE_MAX / 2) {
                next = needed;
                break;
            }
            next *= 2;
        }
        grown = realloc(*buffer, next);
        if (grown == NULL)
            return -1;
        *buffer = grown;
        *capacity = next;
    }
    memcpy(*buffer + *length, data, data_length);
    *length += data_length;
    (*buffer)[*length] = '\0';
    return 0;
}

int
main(int argc, char **argv)
{
    const char *name = "<stdin>";
    char *source = NULL;
    char *end;
    size_t source_len = 0, source_capacity = 1;
    long width = 80;
    MxDocument doc;
    bool plain = false;
    int option, status = EXIT_FAILURE;
    char **paths = NULL;
    int path_count = 0;

    setlocale(LC_CTYPE, "");
    while ((option = getopt(argc, argv, "hpw:")) != -1) {
        switch (option) {
        case 'h':
            usage(stdout);
            return EXIT_SUCCESS;
        case 'p':
            plain = true;
            break;
        case 'w':
            errno = 0;
            width = strtol(optarg, &end, 10);
            if (errno != 0 || *end != '\0' || width < 1 || width > 10000) {
                fprintf(stderr, "mukettex: invalid width: %s\n", optarg);
                return EXIT_FAILURE;
            }
            break;
        default:
            usage(stderr);
            return EXIT_FAILURE;
        }
    }
    if (optind < argc &&
        mx_glob_expand_paths(argc - optind,
                             (const char *const *)(argv + optind),
                             &paths, &path_count) != 0) {
        fputs("mukettex: unable to expand file patterns\n", stderr);
        return EXIT_FAILURE;
    }
    if (optind < argc && path_count == 0) {
        fprintf(stderr, "mukettex: %s: no matches\n", argv[optind]);
        return EXIT_FAILURE;
    }
    if (path_count == 0) {
        char *part;
        size_t part_len;
        if (read_stream(stdin, &part, &part_len) != 0) {
            fprintf(stderr, "mukettex: %s: %s\n", name, strerror(errno));
            return EXIT_FAILURE;
        }
        source = malloc(part_len + 1);
        if (source == NULL) {
            free(part);
            fputs("mukettex: out of memory\n", stderr);
            return EXIT_FAILURE;
        }
        memcpy(source, part, part_len + 1);
        source_len = part_len;
        source_capacity = part_len + 1;
        free(part);
    } else {
        int i;
        name = path_count == 1 ? paths[0] : "<multiple files>";
        for (i = 0; i < path_count; ++i) {
            FILE *stream;
            char *part;
            size_t part_len;

            if (strcmp(paths[i], "-") == 0) {
                stream = stdin;
            } else {
                stream = fopen(paths[i], "rb");
                if (stream == NULL) {
                    fprintf(stderr, "mukettex: %s: %s\n", paths[i],
                            strerror(errno));
                    mx_glob_free_paths(paths, path_count);
                    free(source);
                    return EXIT_FAILURE;
                }
            }
            if (read_stream(stream, &part, &part_len) != 0) {
                fprintf(stderr, "mukettex: %s: %s\n", paths[i],
                        strerror(errno));
                if (stream != stdin)
                    fclose(stream);
                mx_glob_free_paths(paths, path_count);
                free(source);
                return EXIT_FAILURE;
            }
            if (stream != stdin)
                fclose(stream);
            if (i > 0 && append_buffer(&source, &source_len, &source_capacity,
                                       "\n\n", 2) != 0) {
                free(part);
                mx_glob_free_paths(paths, path_count);
                free(source);
                fputs("mukettex: out of memory\n", stderr);
                return EXIT_FAILURE;
            }
            if (append_buffer(&source, &source_len, &source_capacity, part,
                              part_len) != 0) {
                free(part);
                mx_glob_free_paths(paths, path_count);
                free(source);
                fputs("mukettex: out of memory\n", stderr);
                return EXIT_FAILURE;
            }
            free(part);
        }
        mx_glob_free_paths(paths, path_count);
    }

    mx_document_init(&doc, source, source_len);
    if (plain || !isatty(STDOUT_FILENO)) {
        if (mx_document_layout(&doc, (int) width) != 0) {
            fputs("mukettex: Markdown parse failed\n", stderr);
            goto done;
        }
        if (mx_document_write_plain(&doc, stdout) != 0) {
            fputs("mukettex: output failed\n", stderr);
            goto done;
        }
    } else if (mx_terminal_run(&doc, name) != 0) {
        goto done;
    }
    status = EXIT_SUCCESS;

done:
    mx_document_destroy(&doc);
    return status;
}
