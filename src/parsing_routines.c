#define _XOPEN_SOURCE 700

#include "mukettex.h"

#include <ctype.h>
#include <errno.h>
#include <limits.h>
#include <stdlib.h>
#include <string.h>
#include <wchar.h>

#include "../third_party/md4c/src/md4c.h"
#define entity_lookup mx_entity_lookup
#include "../third_party/md4c/src/entity.c"
#undef entity_lookup

typedef struct {
    uintattr_t fg;
    uintattr_t bg;
} MxStyle;

typedef struct {
    MxCellVec cells;
    MD_ALIGN align;
    bool header;
} MxTableCell;

typedef kvec_t(MxTableCell) MxTableCellVec;

typedef struct {
    MxTableCellVec cells;
    bool header;
} MxTableRow;

typedef kvec_t(MxTableRow) MxTableRowVec;

typedef struct {
    MxTableRowVec rows;
    size_t columns;
} MxTable;

typedef struct {
    bool ordered;
    unsigned next;
} MxList;

typedef struct {
    MxDocument *doc;
    MxStyle style;
    MxStyle style_stack[64];
    unsigned style_depth;
    MxCellVec word;
    int line_width;
    int quote_depth;
    int continuation_indent;
    MxList lists[32];
    unsigned list_depth;
    int indent_stack[32];
    unsigned item_depth;
    bool at_line_start;
    bool pending_space;
    bool in_code_block;
    bool in_html_block;
    bool in_table;
    bool in_image;
    bool code_needs_prefix;
    bool line_verbatim;
    bool failed;
    unsigned heading;
    MxTable table;
    MxTableRow *table_row;
    MxTableCell *table_cell;
} MxLayout;

static uint32_t decode_utf8(const char *, size_t, size_t *);

static int
cell_width(uint32_t ch)
{
    int width = wcwidth((wchar_t) ch);
    return width < 0 ? 1 : width;
}

static void
free_line(MxLine *line)
{
    free(line->cells.a);
    line->cells.a = NULL;
    line->cells.n = line->cells.m = 0;
}

static bool
reserve_cells(MxCellVec *vec, size_t additional)
{
    size_t need = vec->n + additional;
    size_t cap;
    MxCell *cells;

    if (need <= vec->m)
        return true;
    cap = vec->m ? vec->m : 16;
    while (cap < need) {
        if (cap > SIZE_MAX / 2)
            return false;
        cap *= 2;
    }
    cells = realloc(vec->a, cap * sizeof(*cells));
    if (cells == NULL)
        return false;
    vec->a = cells;
    vec->m = cap;
    return true;
}

static bool
push_cell(MxCellVec *vec, MxCell cell)
{
    if (!reserve_cells(vec, 1))
        return false;
    vec->a[vec->n++] = cell;
    return true;
}

static bool
push_line(MxDocument *doc, bool unwrapped)
{
    MxLine line;
    MxLine *lines;
    size_t cap;

    kv_init(line.cells);
    line.unwrapped = unwrapped;
    if (doc->lines.n == doc->lines.m) {
        cap = doc->lines.m ? doc->lines.m * 2 : 32;
        lines = realloc(doc->lines.a, cap * sizeof(*lines));
        if (lines == NULL)
            return false;
        doc->lines.a = lines;
        doc->lines.m = cap;
    }
    doc->lines.a[doc->lines.n++] = line;
    return true;
}

static MxLine *
current_line(MxLayout *layout)
{
    if (layout->doc->lines.n == 0 &&
        !push_line(layout->doc, layout->line_verbatim)) {
        layout->failed = true;
        return NULL;
    }
    return &layout->doc->lines.a[layout->doc->lines.n - 1];
}

static bool
append_direct(MxLayout *layout, uint32_t ch, MxStyle style)
{
    MxCell cell = {ch, style.fg, style.bg};
    MxLine *line = current_line(layout);

    if (line == NULL || !push_cell(&line->cells, cell)) {
        layout->failed = true;
        return false;
    }
    layout->line_width += cell_width(ch);
    return true;
}

static bool
append_ascii(MxLayout *layout, const char *text, MxStyle style)
{
    size_t size = strlen(text);
    size_t offset = 0, used;
    uint32_t ch;

    while (offset < size) {
        ch = decode_utf8(text + offset, size - offset, &used);
        offset += used;
        if (!append_direct(layout, ch, style))
            return false;
    }
    return true;
}

static void
emit_prefix(MxLayout *layout)
{
    MxStyle quote = {TB_BLUE | TB_DIM, TB_DEFAULT};
    MxStyle dim = {TB_DEFAULT | TB_DIM, TB_DEFAULT};
    int i;

    if (!layout->at_line_start)
        return;
    for (i = 0; i < layout->quote_depth; ++i)
        append_ascii(layout, "\xE2\x94\x82 ", quote);
    for (i = 0; i < layout->continuation_indent; ++i)
        append_direct(layout, ' ', dim);
    layout->at_line_start = false;
}

static void
new_line(MxLayout *layout, bool unwrapped)
{
    layout->pending_space = false;
    if (!push_line(layout->doc, unwrapped)) {
        layout->failed = true;
        return;
    }
    layout->line_width = 0;
    layout->at_line_start = true;
    layout->line_verbatim = unwrapped;
}

static void
ensure_blank_line(MxLayout *layout)
{
    MxLine *line;

    if (layout->doc->lines.n == 0) {
        new_line(layout, false);
        return;
    }
    line = &layout->doc->lines.a[layout->doc->lines.n - 1];
    if (line->cells.n != 0)
        new_line(layout, false);
    if (layout->doc->lines.n < 2 ||
        layout->doc->lines.a[layout->doc->lines.n - 2].cells.n != 0)
        new_line(layout, false);
}

static int
word_width(const MxCellVec *word)
{
    size_t i;
    int width = 0;
    for (i = 0; i < word->n; ++i)
        width += cell_width(word->a[i].ch);
    return width;
}

static void
flush_word(MxLayout *layout)
{
    MxLine *line;
    int width;
    size_t i;

    if (layout->word.n == 0)
        return;
    emit_prefix(layout);
    width = word_width(&layout->word);
    if (!layout->line_verbatim && layout->doc->width > 1 &&
        layout->line_width > 0 &&
        layout->line_width + (layout->pending_space ? 1 : 0) + width >
            layout->doc->width) {
        new_line(layout, false);
        emit_prefix(layout);
    } else if (layout->pending_space && layout->line_width > 0) {
        append_direct(layout, ' ', layout->style);
    }
    line = current_line(layout);
    if (line == NULL)
        return;
    if (!reserve_cells(&line->cells, layout->word.n)) {
        layout->failed = true;
        return;
    }
    for (i = 0; i < layout->word.n; ++i) {
        line->cells.a[line->cells.n++] = layout->word.a[i];
        layout->line_width += cell_width(layout->word.a[i].ch);
    }
    layout->word.n = 0;
    layout->pending_space = false;
}

static void
queue_rune(MxLayout *layout, uint32_t ch, MxStyle style)
{
    MxCell cell = {ch, style.fg, style.bg};

    if (!push_cell(&layout->word, cell))
        layout->failed = true;
}

static uint32_t
decode_utf8(const char *text, size_t size, size_t *used)
{
    uint32_t ch;
    unsigned char c0;
    int length;

    if (size == 0) {
        *used = 0;
        return 0;
    }
    c0 = (unsigned char) text[0];
    if (c0 < 0x80) {
        *used = 1;
        return c0;
    }
    length = tb_utf8_char_length((char) c0);
    if (length < 2 || length > 4 || (size_t) length > size) {
        *used = 1;
        return 0xfffd;
    }
    if (tb_utf8_char_to_unicode(&ch, text) < 0) {
        *used = 1;
        return 0xfffd;
    }
    *used = (size_t) length;
    return ch;
}

static void
append_flow_text(MxLayout *layout, const char *text, size_t size, MxStyle style)
{
    size_t i = 0, used;
    uint32_t ch;

    while (i < size && !layout->failed) {
        ch = decode_utf8(text + i, size - i, &used);
        i += used;
        if (ch == '\n') {
            flush_word(layout);
            new_line(layout, layout->line_verbatim);
        } else if (ch == '\t' && layout->line_verbatim) {
            int count = 4 - (layout->line_width % 4);
            while (count-- > 0)
                append_direct(layout, ' ', style);
        } else if (iswspace((wint_t) ch)) {
            flush_word(layout);
            layout->pending_space = true;
        } else {
            queue_rune(layout, ch, style);
        }
    }
}

static size_t
decode_entity(const char *text, size_t size, uint32_t decoded[2])
{
    char buffer[64];
    char *end;
    unsigned long value;
    const ENTITY *entity;

    decoded[0] = 0xfffd;
    decoded[1] = 0;
    if (size >= sizeof(buffer) || size < 3)
        return 1;
    memcpy(buffer, text, size);
    buffer[size] = '\0';
    if (buffer[1] == '#') {
        errno = 0;
        value = strtoul(buffer + (buffer[2] == 'x' || buffer[2] == 'X' ? 3 : 2),
            &end, buffer[2] == 'x' || buffer[2] == 'X' ? 16 : 10);
        if (errno == 0 && end == buffer + size - 1 && value <= 0x10ffff &&
            !(value >= 0xd800 && value <= 0xdfff)) {
            decoded[0] = (uint32_t) value;
            return 1;
        }
    }
    entity = mx_entity_lookup(buffer, size);
    if (entity != NULL) {
        decoded[0] = entity->codepoints[0];
        decoded[1] = entity->codepoints[1];
        return decoded[1] == 0 ? 1 : 2;
    }
    return 1;
}

static void
style_push(MxLayout *layout)
{
    if (layout->style_depth < sizeof(layout->style_stack) /
            sizeof(layout->style_stack[0]))
        layout->style_stack[layout->style_depth++] = layout->style;
}

static void
style_pop(MxLayout *layout)
{
    if (layout->style_depth > 0)
        layout->style = layout->style_stack[--layout->style_depth];
}

static void
table_free(MxTable *table)
{
    size_t row, cell;

    for (row = 0; row < table->rows.n; ++row) {
        for (cell = 0; cell < table->rows.a[row].cells.n; ++cell)
            free(table->rows.a[row].cells.a[cell].cells.a);
        free(table->rows.a[row].cells.a);
    }
    free(table->rows.a);
    memset(table, 0, sizeof(*table));
}

static bool
table_push_row(MxLayout *layout, bool header)
{
    MxTableRow row;
    MxTableRow *rows;
    size_t cap;

    kv_init(row.cells);
    row.header = header;
    if (layout->table.rows.n == layout->table.rows.m) {
        cap = layout->table.rows.m ? layout->table.rows.m * 2 : 8;
        rows = realloc(layout->table.rows.a, cap * sizeof(*rows));
        if (rows == NULL)
            return false;
        layout->table.rows.a = rows;
        layout->table.rows.m = cap;
    }
    layout->table.rows.a[layout->table.rows.n++] = row;
    layout->table_row = &layout->table.rows.a[layout->table.rows.n - 1];
    return true;
}

static bool
table_push_cell(MxLayout *layout, MD_ALIGN align, bool header)
{
    MxTableCell cell;
    MxTableCell *cells;
    size_t cap;

    kv_init(cell.cells);
    cell.align = align;
    cell.header = header;
    if (layout->table_row == NULL)
        return false;
    if (layout->table_row->cells.n == layout->table_row->cells.m) {
        cap = layout->table_row->cells.m ? layout->table_row->cells.m * 2 : 8;
        cells = realloc(layout->table_row->cells.a, cap * sizeof(*cells));
        if (cells == NULL)
            return false;
        layout->table_row->cells.a = cells;
        layout->table_row->cells.m = cap;
    }
    layout->table_row->cells.a[layout->table_row->cells.n++] = cell;
    layout->table_cell =
        &layout->table_row->cells.a[layout->table_row->cells.n - 1];
    return true;
}

static int
cells_width(const MxCellVec *cells)
{
    size_t i;
    int width = 0;
    for (i = 0; i < cells->n; ++i)
        width += cell_width(cells->a[i].ch);
    return width;
}

static void
emit_padding(MxLayout *layout, int count, MxStyle style)
{
    while (count-- > 0)
        append_direct(layout, ' ', style);
}

static void
emit_table_rule(MxLayout *layout, const int *widths, size_t columns)
{
    MxStyle style = {TB_BLUE | TB_DIM, TB_DEFAULT};
    size_t col;
    int i;

    append_direct(layout, 0x251c, style);
    for (col = 0; col < columns; ++col) {
        for (i = 0; i < widths[col] + 2; ++i)
            append_direct(layout, 0x2500, style);
        append_direct(layout, col + 1 == columns ? 0x2524 : 0x253c, style);
    }
    new_line(layout, true);
}

static void
emit_table(MxLayout *layout)
{
    MxStyle border = {TB_BLUE | TB_DIM, TB_DEFAULT};
    size_t row, col, i;
    int *widths;

    if (layout->table.columns == 0)
        return;
    widths = calloc(layout->table.columns, sizeof(*widths));
    if (widths == NULL) {
        layout->failed = true;
        return;
    }
    for (row = 0; row < layout->table.rows.n; ++row) {
        MxTableRow *tr = &layout->table.rows.a[row];
        for (col = 0; col < tr->cells.n; ++col) {
            int width = cells_width(&tr->cells.a[col].cells);
            if (width > widths[col])
                widths[col] = width;
        }
    }
    for (col = 0; col < layout->table.columns; ++col)
        if (widths[col] < 1)
            widths[col] = 1;

    flush_word(layout);
    if (current_line(layout) != NULL && current_line(layout)->cells.n != 0)
        new_line(layout, true);
    for (row = 0; row < layout->table.rows.n; ++row) {
        MxTableRow *tr = &layout->table.rows.a[row];
        append_direct(layout, 0x2502, border);
        for (col = 0; col < layout->table.columns; ++col) {
            MxTableCell *tc = col < tr->cells.n ? &tr->cells.a[col] : NULL;
            int content = tc ? cells_width(&tc->cells) : 0;
            int extra = widths[col] - content;
            int left = 0, right = extra;
            if (tc != NULL && tc->align == MD_ALIGN_RIGHT) {
                left = extra;
                right = 0;
            } else if (tc != NULL && tc->align == MD_ALIGN_CENTER) {
                left = extra / 2;
                right = extra - left;
            }
            append_direct(layout, ' ', border);
            emit_padding(layout, left, border);
            if (tc != NULL) {
                for (i = 0; i < tc->cells.n; ++i) {
                    MxCell cell = tc->cells.a[i];
                    if (tr->header)
                        cell.fg |= TB_BOLD;
                    append_direct(layout, cell.ch,
                        (MxStyle){cell.fg, cell.bg});
                }
            }
            emit_padding(layout, right, border);
            append_direct(layout, ' ', border);
            append_direct(layout, 0x2502, border);
        }
        new_line(layout, true);
        if (tr->header &&
            (row + 1 == layout->table.rows.n ||
             !layout->table.rows.a[row + 1].header))
            emit_table_rule(layout, widths, layout->table.columns);
    }
    free(widths);
}

static int
enter_block(MD_BLOCKTYPE type, void *detail, void *userdata)
{
    MxLayout *layout = userdata;
    MxStyle dim = {TB_DEFAULT | TB_DIM, TB_DEFAULT};

    switch (type) {
    case MD_BLOCK_DOC:
        break;
    case MD_BLOCK_QUOTE:
        flush_word(layout);
        if (current_line(layout) != NULL && current_line(layout)->cells.n != 0)
            new_line(layout, false);
        layout->quote_depth++;
        break;
    case MD_BLOCK_UL:
        if (layout->list_depth < 32)
            layout->lists[layout->list_depth++] = (MxList){false, 1};
        break;
    case MD_BLOCK_OL: {
        MD_BLOCK_OL_DETAIL *ol = detail;
        if (layout->list_depth < 32)
            layout->lists[layout->list_depth++] =
                (MxList){true, ol->start};
        break;
    }
    case MD_BLOCK_LI: {
        MD_BLOCK_LI_DETAIL *li = detail;
        char marker[32];
        int length;
        MxList *list;

        flush_word(layout);
        if (current_line(layout) != NULL && current_line(layout)->cells.n != 0)
            new_line(layout, false);
        if (layout->item_depth < 32)
            layout->indent_stack[layout->item_depth++] =
                layout->continuation_indent;
        emit_prefix(layout);
        list = layout->list_depth ? &layout->lists[layout->list_depth - 1] : NULL;
        if (list != NULL && list->ordered)
            length = snprintf(marker, sizeof(marker), "%u. ", list->next++);
        else {
            snprintf(marker, sizeof(marker), "\xE2\x80\xA2 ");
            length = 2;
        }
        append_ascii(layout, marker, dim);
        layout->continuation_indent += length > 0 ? length : 2;
        if (li->is_task) {
            append_ascii(layout,
                li->task_mark == ' ' ? "[ ] " : "[x] ", dim);
            layout->continuation_indent += 4;
        }
        break;
    }
    case MD_BLOCK_H: {
        MD_BLOCK_H_DETAIL *heading = detail;
        flush_word(layout);
        if (current_line(layout) != NULL && current_line(layout)->cells.n != 0)
            new_line(layout, false);
        style_push(layout);
        layout->heading = heading->level;
        layout->style.fg = (heading->level <= 2 ? TB_CYAN : TB_YELLOW) | TB_BOLD;
        if (heading->level == 1)
            layout->style.fg |= TB_UNDERLINE;
        break;
    }
    case MD_BLOCK_HR: {
        int width, i;
        flush_word(layout);
        if (current_line(layout) != NULL && current_line(layout)->cells.n != 0)
            new_line(layout, false);
        emit_prefix(layout);
        width = layout->doc->width - layout->line_width;
        for (i = 0; i < width; ++i)
            append_direct(layout, 0x2500, dim);
        new_line(layout, false);
        break;
    }
    case MD_BLOCK_CODE:
        flush_word(layout);
        if (current_line(layout) != NULL && current_line(layout)->cells.n != 0)
            new_line(layout, true);
        layout->in_code_block = true;
        layout->line_verbatim = !layout->doc->wrap_verbatim;
        current_line(layout)->unwrapped = layout->line_verbatim;
        style_push(layout);
        layout->style = (MxStyle){TB_GREEN, TB_DEFAULT};
        append_ascii(layout, "\xE2\x94\x82 ", dim);
        layout->code_needs_prefix = false;
        break;
    case MD_BLOCK_HTML:
        layout->in_html_block = true;
        style_push(layout);
        layout->style = (MxStyle){TB_MAGENTA | TB_DIM, TB_DEFAULT};
        break;
    case MD_BLOCK_P:
        if (!layout->in_table && current_line(layout) != NULL &&
            current_line(layout)->cells.n != 0)
            new_line(layout, false);
        break;
    case MD_BLOCK_TABLE: {
        MD_BLOCK_TABLE_DETAIL *table = detail;
        memset(&layout->table, 0, sizeof(layout->table));
        layout->table.columns = table->col_count;
        layout->in_table = true;
        break;
    }
    case MD_BLOCK_THEAD:
    case MD_BLOCK_TBODY:
        break;
    case MD_BLOCK_TR:
        if (!table_push_row(layout, type == MD_BLOCK_TR &&
            layout->table.rows.n == 0))
            layout->failed = true;
        break;
    case MD_BLOCK_TH:
    case MD_BLOCK_TD: {
        MD_BLOCK_TD_DETAIL *cell = detail;
        if (!table_push_cell(layout, cell->align, type == MD_BLOCK_TH))
            layout->failed = true;
        break;
    }
    }
    return layout->failed ? -1 : 0;
}

static int
leave_block(MD_BLOCKTYPE type, void *detail, void *userdata)
{
    MxLayout *layout = userdata;
    (void) detail;

    switch (type) {
    case MD_BLOCK_DOC:
        flush_word(layout);
        break;
    case MD_BLOCK_QUOTE:
        flush_word(layout);
        layout->quote_depth--;
        ensure_blank_line(layout);
        break;
    case MD_BLOCK_UL:
    case MD_BLOCK_OL:
        if (layout->list_depth > 0)
            layout->list_depth--;
        ensure_blank_line(layout);
        break;
    case MD_BLOCK_LI:
        flush_word(layout);
        layout->continuation_indent = layout->item_depth > 0 ?
            layout->indent_stack[--layout->item_depth] : 0;
        if (current_line(layout) != NULL &&
            current_line(layout)->cells.n != 0)
            new_line(layout, false);
        break;
    case MD_BLOCK_H:
        flush_word(layout);
        style_pop(layout);
        layout->heading = 0;
        ensure_blank_line(layout);
        break;
    case MD_BLOCK_HR:
        break;
    case MD_BLOCK_CODE:
        flush_word(layout);
        layout->in_code_block = false;
        layout->code_needs_prefix = false;
        layout->line_verbatim = false;
        style_pop(layout);
        ensure_blank_line(layout);
        break;
    case MD_BLOCK_HTML:
        flush_word(layout);
        layout->in_html_block = false;
        style_pop(layout);
        ensure_blank_line(layout);
        break;
    case MD_BLOCK_P:
        if (!layout->in_table) {
            flush_word(layout);
            ensure_blank_line(layout);
        }
        break;
    case MD_BLOCK_TABLE:
        layout->in_table = false;
        emit_table(layout);
        table_free(&layout->table);
        ensure_blank_line(layout);
        break;
    case MD_BLOCK_THEAD:
    case MD_BLOCK_TBODY:
    case MD_BLOCK_TR:
        layout->table_row = NULL;
        break;
    case MD_BLOCK_TH:
    case MD_BLOCK_TD:
        layout->table_cell = NULL;
        break;
    }
    return layout->failed ? -1 : 0;
}

static int
enter_span(MD_SPANTYPE type, void *detail, void *userdata)
{
    MxLayout *layout = userdata;
    (void) detail;

    style_push(layout);
    switch (type) {
    case MD_SPAN_EM:
        layout->style.fg |= TB_ITALIC;
        break;
    case MD_SPAN_STRONG:
        layout->style.fg |= TB_BOLD;
        break;
    case MD_SPAN_A:
    case MD_SPAN_WIKILINK:
        layout->style.fg = TB_CYAN | TB_UNDERLINE |
            (layout->style.fg & (TB_BOLD | TB_ITALIC));
        break;
    case MD_SPAN_IMG:
        layout->in_image = true;
        layout->style.fg = TB_MAGENTA | TB_ITALIC;
        append_flow_text(layout, "[image: ", 8, layout->style);
        break;
    case MD_SPAN_CODE:
    case MD_SPAN_LATEXMATH:
    case MD_SPAN_LATEXMATH_DISPLAY:
        layout->style.fg = TB_GREEN |
            (layout->style.fg & (TB_BOLD | TB_ITALIC));
        layout->style.bg = TB_BLACK;
        break;
    case MD_SPAN_DEL:
#ifdef TB_STRIKEOUT
        layout->style.fg |= TB_STRIKEOUT;
#else
        layout->style.fg |= TB_DIM;
#endif
        break;
    case MD_SPAN_U:
        layout->style.fg |= TB_UNDERLINE;
        break;
    }
    return layout->failed ? -1 : 0;
}

static int
leave_span(MD_SPANTYPE type, void *detail, void *userdata)
{
    MxLayout *layout = userdata;
    (void) detail;

    if (type == MD_SPAN_IMG) {
        append_flow_text(layout, "]", 1, layout->style);
        layout->in_image = false;
    }
    style_pop(layout);
    return layout->failed ? -1 : 0;
}

static int
text_callback(MD_TEXTTYPE type, const MD_CHAR *text, MD_SIZE size,
    void *userdata)
{
    MxLayout *layout = userdata;
    MxCellVec *target;
    size_t i = 0, used, count, entity_index;
    uint32_t ch;
    uint32_t decoded[2];

    if (layout->in_table && layout->table_cell != NULL) {
        target = &layout->table_cell->cells;
        if (type == MD_TEXT_BR || type == MD_TEXT_SOFTBR) {
            if (!push_cell(target, (MxCell){
                    ' ', layout->style.fg, layout->style.bg})) {
                layout->failed = true;
                return -1;
            }
            return 0;
        }
        while (i < size) {
            if (type == MD_TEXT_ENTITY) {
                count = decode_entity(text, size, decoded);
                i = size;
                for (entity_index = 0; entity_index < count; ++entity_index) {
                    if (!push_cell(target, (MxCell){decoded[entity_index],
                            layout->style.fg, layout->style.bg})) {
                        layout->failed = true;
                        return -1;
                    }
                }
                continue;
            } else {
                ch = decode_utf8(text + i, size - i, &used);
                i += used;
            }
            if (ch == '\n' || ch == '\t')
                ch = ' ';
            if (!push_cell(target,
                    (MxCell){ch, layout->style.fg, layout->style.bg})) {
                layout->failed = true;
                return -1;
            }
        }
        return 0;
    }

    switch (type) {
    case MD_TEXT_BR:
        flush_word(layout);
        new_line(layout, false);
        break;
    case MD_TEXT_SOFTBR:
        flush_word(layout);
        layout->pending_space = true;
        break;
    case MD_TEXT_ENTITY:
        count = decode_entity(text, size, decoded);
        for (entity_index = 0; entity_index < count; ++entity_index)
            queue_rune(layout, decoded[entity_index], layout->style);
        break;
    case MD_TEXT_NULLCHAR:
        queue_rune(layout, 0xfffd, layout->style);
        break;
    case MD_TEXT_CODE:
    case MD_TEXT_HTML:
        if (layout->in_code_block || layout->in_html_block) {
            flush_word(layout);
            while (i < size) {
                ch = decode_utf8(text + i, size - i, &used);
                i += used;
                if (ch == '\n') {
                    new_line(layout, layout->line_verbatim);
                    layout->code_needs_prefix = layout->in_code_block;
                } else {
                    if (layout->code_needs_prefix) {
                        append_ascii(layout, "\xE2\x94\x82 ",
                            (MxStyle){TB_DEFAULT | TB_DIM, TB_DEFAULT});
                        layout->code_needs_prefix = false;
                    }
                    if (ch == '\t') {
                        int count = 4 - (layout->line_width % 4);
                        while (count-- > 0)
                            append_direct(layout, ' ', layout->style);
                    } else {
                        if (layout->in_code_block &&
                            layout->doc->wrap_verbatim &&
                            layout->line_width > 2 &&
                            layout->line_width + cell_width(ch) >
                                layout->doc->width) {
                            new_line(layout, false);
                            append_ascii(layout, "\xE2\x94\x82 ",
                                (MxStyle){TB_DEFAULT | TB_DIM, TB_DEFAULT});
                        }
                        append_direct(layout, ch, layout->style);
                    }
                }
            }
        } else {
            append_flow_text(layout, text, size, layout->style);
        }
        break;
    case MD_TEXT_NORMAL:
    case MD_TEXT_LATEXMATH:
        append_flow_text(layout, text, size, layout->style);
        break;
    }
    return layout->failed ? -1 : 0;
}

static void
clear_lines(MxDocument *doc)
{
    size_t i;
    for (i = 0; i < doc->lines.n; ++i)
        free_line(&doc->lines.a[i]);
    free(doc->lines.a);
    kv_init(doc->lines);
}

int
mx_document_init(MxDocument *doc, char *source, size_t source_len)
{
    memset(doc, 0, sizeof(*doc));
    doc->source = source;
    doc->source_len = source_len;
    kv_init(doc->lines);
    return 0;
}

void
mx_document_destroy(MxDocument *doc)
{
    clear_lines(doc);
    free(doc->source);
    memset(doc, 0, sizeof(*doc));
}

int
mx_document_layout(MxDocument *doc, int width)
{
    MD_PARSER parser = {
        .abi_version = 0,
        .flags = MD_DIALECT_GITHUB,
        .enter_block = enter_block,
        .leave_block = leave_block,
        .enter_span = enter_span,
        .leave_span = leave_span,
        .text = text_callback,
        .debug_log = NULL,
        .syntax = NULL
    };
    MxLayout layout;
    int result;

    clear_lines(doc);
    doc->width = width > 0 ? width : 1;
    memset(&layout, 0, sizeof(layout));
    layout.doc = doc;
    layout.style = (MxStyle){TB_DEFAULT, TB_DEFAULT};
    layout.at_line_start = true;
    kv_init(layout.word);
    result = md_parse(doc->source, (MD_SIZE) doc->source_len, &parser, &layout);
    free(layout.word.a);
    table_free(&layout.table);
    if (result != 0 || layout.failed) {
        clear_lines(doc);
        return -1;
    }
    while (doc->lines.n > 1 &&
        doc->lines.a[doc->lines.n - 1].cells.n == 0 &&
        doc->lines.a[doc->lines.n - 2].cells.n == 0) {
        free_line(&doc->lines.a[--doc->lines.n]);
    }
    return 0;
}

int
mx_document_write_plain(const MxDocument *doc, FILE *out)
{
    size_t line, cell;
    char encoded[8];
    int length;

    for (line = 0; line < doc->lines.n; ++line) {
        for (cell = 0; cell < doc->lines.a[line].cells.n; ++cell) {
            length = tb_utf8_unicode_to_char(encoded,
                doc->lines.a[line].cells.a[cell].ch);
            if (length <= 0 ||
                fwrite(encoded, 1, (size_t) length, out) != (size_t) length)
                return -1;
        }
        if (fputc('\n', out) == EOF)
            return -1;
    }
    return ferror(out) ? -1 : 0;
}
