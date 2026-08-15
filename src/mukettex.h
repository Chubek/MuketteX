#ifndef MUKETTEX_H
#define MUKETTEX_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>

#include "../third_party/klib/kvec.h"
#include "../third_party/termbox2/termbox2.h"

typedef struct {
    uint32_t ch;
    uintattr_t fg;
    uintattr_t bg;
} MxCell;

typedef kvec_t(MxCell) MxCellVec;

typedef struct {
    MxCellVec cells;
    bool unwrapped;
} MxLine;

typedef kvec_t(MxLine) MxLineVec;

typedef struct {
    char *source;
    size_t source_len;
    int width;
    bool wrap_verbatim;
    MxLineVec lines;
} MxDocument;

int mx_document_init(MxDocument *doc, char *source, size_t source_len);
void mx_document_destroy(MxDocument *doc);
int mx_document_layout(MxDocument *doc, int width);
int mx_document_write_plain(const MxDocument *doc, FILE *out);

int mx_terminal_run(MxDocument *doc, const char *name);

#endif
