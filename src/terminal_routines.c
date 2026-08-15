#define _DEFAULT_SOURCE
#define TB_IMPL
#if defined(__GNUC__)
#pragma GCC diagnostic ignored "-Wunused-function"
#endif
#include "mukettex.h"

#include <stdio.h>
#include <string.h>

typedef struct {
    size_t top;
    int left;
    bool help;
} MxView;

static int
cell_width(uint32_t ch)
{
    int width = tb_wcwidth(ch);
    return width < 0 ? 1 : width;
}

static void
clamp_view(const MxDocument *doc, MxView *view, int body_height)
{
    size_t maximum = doc->lines.n > (size_t) body_height ?
        doc->lines.n - (size_t) body_height : 0;

    if (view->top > maximum)
        view->top = maximum;
    if (view->left < 0)
        view->left = 0;
}

static void
paint_line(const MxLine *line, int y, int width, int left)
{
    int logical_x = 0, x, cw;
    size_t i;

    for (i = 0; i < line->cells.n; ++i) {
        MxCell cell = line->cells.a[i];
        cw = cell_width(cell.ch);
        if (logical_x + cw <= left) {
            logical_x += cw;
            continue;
        }
        x = logical_x - left;
        if (x >= width)
            break;
        if (x >= 0)
            tb_set_cell(x, y, cell.ch, cell.fg, cell.bg);
        logical_x += cw;
    }
}

static void
paint_status(const MxDocument *doc, const char *name, const MxView *view,
    int width, int height)
{
    char status[512];
    unsigned percent;

    if (height <= 0)
        return;
    percent = doc->lines.n == 0 ? 100 :
        (unsigned) (((view->top + 1) * 100) / doc->lines.n);
    if (percent > 100)
        percent = 100;
    snprintf(status, sizeof(status), " %s  %zu/%zu  %u%%  %s ",
        name, doc->lines.n ? view->top + 1 : 0, doc->lines.n, percent,
        view->left ? "\xE2\x86\x94 horizontal" :
        "q quit  ? help");
    tb_print(0, height - 1, TB_BLACK | TB_BOLD, TB_WHITE, status);
    {
        size_t printed = 0;
        int i = 0, used;
        uint32_t ch;
        while (status[i] != '\0') {
            used = tb_utf8_char_to_unicode(&ch, status + i);
            if (used <= 0)
                break;
            printed += (size_t) cell_width(ch);
            i += used;
        }
        while ((int) printed < width) {
            tb_set_cell((int) printed++, height - 1, ' ',
                TB_BLACK | TB_BOLD, TB_WHITE);
        }
    }
}

static void
paint_help(int width, int height)
{
    static const char *const lines[] = {
        "MuketteX keys",
        "",
        "j / Down / Enter    line down",
        "k / Up              line up",
        "d / Space / PgDn    page down",
        "u / b / PgUp        page up",
        "g / Home            top",
        "G / End             bottom",
        "h / Left            scroll left",
        "l / Right           scroll right",
        "w                   toggle code wrapping",
        "q / Esc / ?         close",
    };
    int box_width = width < 42 ? width : 42;
    int x = (width - box_width) / 2;
    int y = (height - (int) (sizeof(lines) / sizeof(lines[0]))) / 2;
    size_t i;
    int row, col;

    if (y < 0)
        y = 0;
    for (row = 0; row < (int) (sizeof(lines) / sizeof(lines[0])) &&
            y + row < height; ++row) {
        for (col = 0; col < box_width; ++col)
            tb_set_cell(x + col, y + row, ' ', TB_WHITE, TB_BLUE);
        tb_print(x + 1, y + row,
            row == 0 ? TB_WHITE | TB_BOLD : TB_WHITE, TB_BLUE, lines[row]);
    }
    (void) i;
}

static void
paint(const MxDocument *doc, const char *name, const MxView *view)
{
    int width = tb_width();
    int height = tb_height();
    int body_height = height > 1 ? height - 1 : height;
    int row;
    size_t line;

    tb_clear();
    for (row = 0; row < body_height; ++row) {
        line = view->top + (size_t) row;
        if (line >= doc->lines.n)
            break;
        paint_line(&doc->lines.a[line], row, width,
            doc->lines.a[line].unwrapped ? view->left : 0);
    }
    if (height > 1)
        paint_status(doc, name, view, width, height);
    if (view->help)
        paint_help(width, body_height);
    tb_present();
}

static void
move_page(MxView *view, int amount)
{
    if (amount < 0 && view->top < (size_t) -amount)
        view->top = 0;
    else
        view->top += amount;
}

int
mx_terminal_run(MxDocument *doc, const char *name)
{
    struct tb_event event;
    MxView view = {0, 0, false};
    int width, height, body_height, result;
    bool running = true;

    result = tb_init();
    if (result != TB_OK) {
        fprintf(stderr, "mukettex: terminal initialization failed (%d)\n",
            result);
        return -1;
    }
    tb_set_input_mode(TB_INPUT_ESC | TB_INPUT_MOUSE);
    tb_set_output_mode(TB_OUTPUT_NORMAL);
    width = tb_width();
    if (mx_document_layout(doc, width) != 0) {
        tb_shutdown();
        return -1;
    }

    while (running) {
        height = tb_height();
        body_height = height > 1 ? height - 1 : height;
        clamp_view(doc, &view, body_height);
        paint(doc, name, &view);
        result = tb_poll_event(&event);
        if (result != TB_OK)
            continue;
        if (event.type == TB_EVENT_RESIZE) {
            size_t old_top = view.top;
            width = event.w > 0 ? event.w : tb_width();
            if (mx_document_layout(doc, width) != 0) {
                tb_shutdown();
                return -1;
            }
            view.top = old_top;
            continue;
        }
        if (event.type == TB_EVENT_MOUSE) {
            if (event.key == TB_KEY_MOUSE_WHEEL_UP)
                move_page(&view, -3);
            else if (event.key == TB_KEY_MOUSE_WHEEL_DOWN)
                move_page(&view, 3);
            continue;
        }
        if (event.type != TB_EVENT_KEY)
            continue;
        if (view.help) {
            view.help = false;
            continue;
        }
        switch (event.key) {
        case TB_KEY_ESC:
            running = false;
            break;
        case TB_KEY_ARROW_DOWN:
        case TB_KEY_ENTER:
            move_page(&view, 1);
            break;
        case TB_KEY_ARROW_UP:
            move_page(&view, -1);
            break;
        case TB_KEY_PGDN:
        case TB_KEY_CTRL_D:
            move_page(&view, body_height > 2 ? body_height - 2 : 1);
            break;
        case TB_KEY_PGUP:
        case TB_KEY_CTRL_U:
        case TB_KEY_CTRL_B:
            move_page(&view, -(body_height > 2 ? body_height - 2 : 1));
            break;
        case TB_KEY_HOME:
            view.top = 0;
            break;
        case TB_KEY_END:
            view.top = doc->lines.n;
            break;
        case TB_KEY_ARROW_LEFT:
            view.left -= 4;
            break;
        case TB_KEY_ARROW_RIGHT:
            view.left += 4;
            break;
        case TB_KEY_CTRL_L:
            tb_invalidate();
            break;
        default:
            switch (event.ch) {
            case 'q': case 'Q':
                running = false;
                break;
            case 'j':
                move_page(&view, 1);
                break;
            case 'k':
                move_page(&view, -1);
                break;
            case 'd': case ' ':
                move_page(&view, body_height > 2 ? body_height - 2 : 1);
                break;
            case 'u': case 'b':
                move_page(&view, -(body_height > 2 ? body_height - 2 : 1));
                break;
            case 'g':
                view.top = 0;
                break;
            case 'G':
                view.top = doc->lines.n;
                break;
            case 'h':
                view.left -= 4;
                break;
            case 'l':
                view.left += 4;
                break;
            case 'w':
                doc->wrap_verbatim = !doc->wrap_verbatim;
                if (mx_document_layout(doc, tb_width()) != 0) {
                    tb_shutdown();
                    return -1;
                }
                view.left = 0;
                break;
            case '?':
                view.help = true;
                break;
            }
            break;
        }
    }
    tb_shutdown();
    return 0;
}
