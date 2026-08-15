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
    fputs("usage: mukettex [-p] [-w width] [file|-]\n"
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

int
main(int argc, char **argv)
{
    const char *path = NULL;
    const char *name = "<stdin>";
    char *source;
    char *end;
    size_t source_len;
    long width = 80;
    FILE *stream = stdin;
    MxDocument doc;
    bool plain = false;
    int option, status = EXIT_FAILURE;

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
    if (optind < argc) {
        path = argv[optind++];
        if (optind != argc) {
            usage(stderr);
            return EXIT_FAILURE;
        }
    }
    if (path != NULL && strcmp(path, "-") != 0) {
        stream = fopen(path, "rb");
        if (stream == NULL) {
            fprintf(stderr, "mukettex: %s: %s\n", path, strerror(errno));
            return EXIT_FAILURE;
        }
        name = path;
    }
    if (read_stream(stream, &source, &source_len) != 0) {
        fprintf(stderr, "mukettex: %s: %s\n", name, strerror(errno));
        if (stream != stdin)
            fclose(stream);
        return EXIT_FAILURE;
    }
    if (stream != stdin)
        fclose(stream);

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
