/*
 * nano_sph.c - Console text editor (80x25 VGA, GNU nano style) for SpheraOS/32
 * Compile inside SpheraOS with TCC.SPH:
 *   run tcc.sph nano_sph.c -o nano.sph
 *   run nano.sph [filename]
 */

#define MAX_TEXT  65536
#define MAX_CUT   1024
#define VIEW_COLS 80
#define VIEW_ROWS 21

#define K_UP     0x148
#define K_DOWN   0x150
#define K_LEFT   0x14B
#define K_RIGHT  0x14D
#define K_HOME   0x147
#define K_END    0x14F
#define K_PGUP   0x149
#define K_PGDN   0x151
#define K_DEL    0x153

#define CTRL_A   1
#define CTRL_C   3
#define CTRL_E   5
#define CTRL_G   7
#define CTRL_K   11
#define CTRL_O   15
#define CTRL_R   18
#define CTRL_U   21
#define CTRL_V   22
#define CTRL_W   23
#define CTRL_X   24
#define CTRL_Y   25

static inline unsigned int sys0(unsigned int fn) {
    unsigned int r;
    __asm__ __volatile__("int $0x60" : "=a"(r) : "a"(fn) : "memory", "cc");
    return r;
}

static inline unsigned int sys1(unsigned int fn, unsigned int b) {
    unsigned int r;
    __asm__ __volatile__("int $0x60" : "=a"(r) : "a"(fn), "b"(b) : "memory", "cc");
    return r;
}

static inline unsigned int sys3(unsigned int fn, unsigned int b, unsigned int c, unsigned int d) {
    unsigned int r;
    __asm__ __volatile__("int $0x60" : "=a"(r) : "a"(fn), "b"(b), "c"(c), "d"(d) : "memory", "cc");
    return r;
}

static inline void outb(unsigned short port, unsigned char val) {
    __asm__ __volatile__("outb %0, %1" : : "a"(val), "Nd"(port));
}

static void sys_print(const char *s) { sys1(2, (unsigned int)s); }
static void sys_cls(void)            { sys0(5); }
static void sys_sleep(int ms)        { sys1(7, (unsigned int)ms); }
static int sys_readfile(const char *name, void *buf, int max) {
    return (int)sys3(15, (unsigned int)name, (unsigned int)buf, (unsigned int)max);
}
static int sys_writefile(const char *name, const void *buf, int len) {
    return (int)sys3(16, (unsigned int)name, (unsigned int)buf, (unsigned int)len);
}
static int sys_argc(void)            { return (int)sys0(18); }
static char *sys_argv(int i)         { return (char *)sys1(19, (unsigned int)i); }

/* Use int 0x60 eax=11 (kbd_get) so extended keys 0x148..0x153 are not truncated to AL */
static int sys_getc(void) {
    for (;;) {
        int r = (int)sys0(11);
        if (r > 0) return r;
        sys_sleep(10);
    }
}

static int my_strlen(const char *s) {
    int n = 0;
    while (s[n]) n++;
    return n;
}

static void my_strcpy(char *dst, const char *src) {
    while ((*dst++ = *src++)) {}
}

static int my_strncmp(const char *a, const char *b, int n) {
    for (int i = 0; i < n; i++) {
        if (a[i] != b[i] || a[i] == 0) return (unsigned char)a[i] - (unsigned char)b[i];
    }
    return 0;
}

static char *append_str(char *p, const char *s) {
    while (*s) *p++ = *s++;
    *p = 0;
    return p;
}

static char *append_int(char *p, int v) {
    char tmp[16];
    int n = 0;
    if (v < 0) {
        *p++ = '-';
        v = -v;
    }
    if (v == 0) {
        *p++ = '0';
        *p = 0;
        return p;
    }
    while (v > 0) {
        tmp[n++] = (char)('0' + (v % 10));
        v /= 10;
    }
    while (n > 0) *p++ = tmp[--n];
    *p = 0;
    return p;
}

static char text_buf[MAX_TEXT];
static char cut_buf[MAX_CUT];
static char tmp_buf[MAX_TEXT];
static char filename[64];
static char status_msg[80];
static char search_str[64];

static int text_len;
static int cut_len;
static int cur_pos;
static int scroll_y;
static int scroll_x;
static int modified;
static int blink_on;

static int line_start(int pos) {
    while (pos > 0 && text_buf[pos - 1] != '\n') pos--;
    return pos;
}

static int line_end(int pos) {
    while (pos < text_len && text_buf[pos] != '\n') pos++;
    return pos;
}

static int count_lines(void) {
    int n = 1;
    for (int i = 0; i < text_len; i++) {
        if (text_buf[i] == '\n') n++;
    }
    return n;
}

static void get_cursor_rc(int *out_r, int *out_c) {
    int r = 0, c = 0;
    for (int i = 0; i < cur_pos; i++) {
        if (text_buf[i] == '\n') {
            r++;
            c = 0;
        } else {
            c++;
        }
    }
    *out_r = r;
    *out_c = c;
}

static int offset_of_line(int target_row) {
    int i = 0, r = 0;
    if (target_row <= 0) return 0;
    while (i < text_len && r < target_row) {
        if (text_buf[i] == '\n') r++;
        i++;
    }
    return i;
}

static void move_to_rc(int row, int col) {
    if (row < 0) row = 0;
    int p = offset_of_line(row);
    int e = line_end(p);
    cur_pos = (p + col <= e) ? (p + col) : e;
}

static void ensure_visible(void) {
    int r, c;
    get_cursor_rc(&r, &c);
    if (r < scroll_y) scroll_y = r;
    if (r >= scroll_y + VIEW_ROWS) scroll_y = r - VIEW_ROWS + 1;
    if (c < scroll_x) scroll_x = c;
    if (c >= scroll_x + VIEW_COLS) scroll_x = c - VIEW_COLS + 1;
}

static void insert_char(int ch) {
    if (text_len >= MAX_TEXT - 2) {
        my_strcpy(status_msg, "[ Buffer full! ]");
        return;
    }
    for (int i = text_len; i > cur_pos; i--) {
        text_buf[i] = text_buf[i - 1];
    }
    text_buf[cur_pos] = (char)ch;
    cur_pos++;
    text_len++;
    text_buf[text_len] = 0;
    modified = 1;
}

static void delete_char_at(int pos) {
    if (pos < 0 || pos >= text_len) return;
    for (int i = pos; i < text_len - 1; i++) {
        text_buf[i] = text_buf[i + 1];
    }
    text_len--;
    text_buf[text_len] = 0;
    modified = 1;
}

static void cut_line(void) {
    int s = line_start(cur_pos);
    int e = line_end(cur_pos);
    if (e < text_len && text_buf[e] == '\n') e++;
    int del_len = e - s;
    if (del_len <= 0) return;

    cut_len = del_len;
    if (cut_len >= MAX_CUT) cut_len = MAX_CUT - 1;
    for (int i = 0; i < cut_len; i++) cut_buf[i] = text_buf[s + i];
    cut_buf[cut_len] = 0;

    for (int i = s; i < text_len - del_len; i++) {
        text_buf[i] = text_buf[i + del_len];
    }
    text_len -= del_len;
    text_buf[text_len] = 0;
    cur_pos = (s > text_len) ? text_len : s;
    modified = 1;
    my_strcpy(status_msg, "[ Cut 1 line ]");
}

static void paste_line(void) {
    int ls = line_start(cur_pos);
    if (cut_len <= 0) {
        my_strcpy(status_msg, "[ Cutbuffer is empty ]");
        return;
    }
    if (text_len + cut_len >= MAX_TEXT - 2) {
        my_strcpy(status_msg, "[ Buffer full! ]");
        return;
    }
    for (int i = text_len - 1; i >= ls; i--) {
        text_buf[i + cut_len] = text_buf[i];
    }
    for (int i = 0; i < cut_len; i++) {
        text_buf[ls + i] = cut_buf[i];
    }
    text_len += cut_len;
    text_buf[text_len] = 0;
    cur_pos = ls + cut_len;
    modified = 1;
    my_strcpy(status_msg, "[ Pasted ]");
}

static void vga_set_cursor(int row, int col) {
    unsigned short pos = (unsigned short)(row * 80 + col);
    outb(0x3D4, 0x0F);
    outb(0x3D5, (unsigned char)(pos & 0xFF));
    outb(0x3D4, 0x0E);
    outb(0x3D5, (unsigned char)((pos >> 8) & 0xFF));
}

static void vga_clear_row(int row, unsigned char attr) {
    volatile unsigned short *vga = (volatile unsigned short *)0xB8000;
    int base = row * 80;
    unsigned short blank = (unsigned short)' ' | ((unsigned short)attr << 8);
    for (int i = 0; i < 80; i++) vga[base + i] = blank;
}

static void vga_write_at(int row, int col, const char *s, unsigned char attr) {
    volatile unsigned short *vga = (volatile unsigned short *)0xB8000;
    int base = row * 80;
    for (int i = 0; s[i] && col + i < 80; i++) {
        vga[base + col + i] = (unsigned short)(unsigned char)s[i] | ((unsigned short)attr << 8);
    }
}

static void draw_key_hint(int row, int col, const char *key, const char *label) {
    vga_write_at(row, col, key, 0x70);
    vga_write_at(row, col + my_strlen(key) + 1, label, 0x07);
}

static void render(void) {
    volatile unsigned short *vga = (volatile unsigned short *)0xB8000;
    int cur_r, cur_c;

    ensure_visible();
    get_cursor_rc(&cur_r, &cur_c);

    /* Top bar: GNU nano 7.2 | centered filename | Modified */
    vga_clear_row(0, 0x70);
    vga_write_at(0, 2, "GNU nano 7.2", 0x70);
    const char *fn_show = filename[0] ? filename : "New Buffer";
    int fn_len = my_strlen(fn_show);
    int fn_col = (80 - fn_len) / 2;
    if (fn_col < 18) fn_col = 18;
    vga_write_at(0, fn_col, fn_show, 0x70);
    if (modified) vga_write_at(0, 70, "Modified", 0x70);

    /* Text area (rows 1..21) */
    int p = offset_of_line(scroll_y);
    for (int row = 0; row < VIEW_ROWS; row++) {
        int e = line_end(p);
        int line_len = e - p;
        int cur_on_row = (scroll_y + row == cur_r);
        int vga_row = row + 1;
        for (int col = 0; col < VIEW_COLS; col++) {
            int src_col = scroll_x + col;
            int idx = p + src_col;
            unsigned char ch = ' ';
            if (src_col < line_len) {
                ch = (unsigned char)text_buf[idx];
                if (ch == '\t') ch = ' ';
            }
            unsigned char attr = (blink_on && cur_on_row && idx == cur_pos) ? 0x70 : 0x07;
            vga[vga_row * 80 + col] = (unsigned short)ch | ((unsigned short)attr << 8);
        }
        p = (e < text_len) ? (e + 1) : text_len;
    }

    /* Status bar (row 22): centered inverted badge when non-empty */
    vga_clear_row(22, 0x07);
    if (status_msg[0]) {
        int slen = my_strlen(status_msg);
        if (slen > 78) slen = 78;
        int scol = (80 - (slen + 2)) / 2;
        if (scol < 0) scol = 0;
        vga[22 * 80 + scol] = (unsigned short)' ' | (0x70 << 8);
        for (int i = 0; i < slen; i++) {
            vga[22 * 80 + scol + 1 + i] = (unsigned short)(unsigned char)status_msg[i] | (0x70 << 8);
        }
        vga[22 * 80 + scol + 1 + slen] = (unsigned short)' ' | (0x70 << 8);
    }

    /* Bottom shortcut bars (rows 23..24): inverted key badges + normal labels */
    vga_clear_row(23, 0x07);
    draw_key_hint(23,  0, "^G", "Help");
    draw_key_hint(23, 16, "^O", "Write Out");
    draw_key_hint(23, 32, "^W", "Where Is");
    draw_key_hint(23, 48, "^K", "Cut");
    draw_key_hint(23, 64, "^C", "Location");

    vga_clear_row(24, 0x07);
    draw_key_hint(24,  0, "^X", "Exit");
    draw_key_hint(24, 16, "^R", "Read File");
    draw_key_hint(24, 32, "^Y", "Prev Page");
    draw_key_hint(24, 48, "^V", "Next Page");
    draw_key_hint(24, 64, "^U", "Paste");

    if (blink_on) {
        vga_set_cursor((cur_r - scroll_y) + 1, cur_c - scroll_x);
    } else {
        vga_set_cursor(22, 79);
    }
}

static int prompt_input(const char *prompt, char *buf, int max_len) {
    int len = my_strlen(buf);
    for (;;) {
        char *sp = append_str(status_msg, prompt);
        sp = append_str(sp, buf);
        *sp++ = '_';
        *sp = 0;
        blink_on = 0;
        render();

        int k = sys_getc();
        if (k == 13 || k == 10) {
            status_msg[0] = 0;
            return 1;
        }
        if (k == 27 || k == CTRL_C) {
            my_strcpy(status_msg, "[ Cancelled ]");
            return 0;
        }
        if (k == 8) {
            if (len > 0) buf[--len] = 0;
        } else if (k >= 32 && k <= 126 && len < max_len - 1) {
            buf[len++] = (char)k;
            buf[len] = 0;
        }
    }
}

static void do_save(void) {
    if (!prompt_input("File Name to Write: ", filename, 63)) return;
    if (filename[0] == 0) {
        my_strcpy(status_msg, "[ No file name ]");
        return;
    }
    int r = sys_writefile(filename, text_buf, text_len);
    if (r < 0) {
        my_strcpy(status_msg, "[ Error writing file ]");
    } else {
        modified = 0;
        char *sp = append_str(status_msg, "[ Wrote ");
        sp = append_int(sp, count_lines());
        append_str(sp, " lines ]");
    }
}

static void do_read_file(void) {
    char ins_name[64];
    ins_name[0] = 0;
    if (!prompt_input("File to insert: ", ins_name, 63)) return;
    if (ins_name[0] == 0) return;

    int n = sys_readfile(ins_name, tmp_buf, MAX_TEXT - 1);
    if (n < 0) {
        my_strcpy(status_msg, "[ File not found ]");
        return;
    }
    if (text_len + n >= MAX_TEXT - 2) n = MAX_TEXT - 2 - text_len;
    if (n > 0) {
        for (int i = text_len - 1; i >= cur_pos; i--) {
            text_buf[i + n] = text_buf[i];
        }
        for (int i = 0; i < n; i++) {
            text_buf[cur_pos + i] = tmp_buf[i];
        }
        text_len += n;
        text_buf[text_len] = 0;
        cur_pos += n;
        modified = 1;
        char *sp = append_str(status_msg, "[ Read ");
        sp = append_int(sp, n);
        append_str(sp, " bytes ]");
    }
}

static void do_search(void) {
    if (!prompt_input("Search: ", search_str, 63)) return;
    int slen = my_strlen(search_str);
    if (slen == 0 || text_len == 0) return;

    for (int i = 1; i <= text_len; i++) {
        int pos = (cur_pos + i) % text_len;
        if (pos + slen <= text_len && my_strncmp(text_buf + pos, search_str, slen) == 0) {
            cur_pos = pos;
            my_strcpy(status_msg, "[ Found ]");
            return;
        }
    }
    my_strcpy(status_msg, "[ Not found ]");
}

static void show_help(void) {
    sys_cls();
    sys_print("GNU nano 7.2 for SpheraOS/32\n\n");
    sys_print("  ^G       Display this help\n");
    sys_print("  ^O       Write file to disk (Save)\n");
    sys_print("  ^X       Exit nano\n");
    sys_print("  ^R       Insert another file\n");
    sys_print("  ^W       Search forward\n");
    sys_print("  ^K       Cut current line\n");
    sys_print("  ^U       Paste cut line\n");
    sys_print("  ^C       Show cursor position\n");
    sys_print("  ^A / ^E  Start / End of line\n");
    sys_print("  ^Y / ^V  Page Up / Page Down\n");
    sys_print("  Arrows   Move cursor\n\n");
    sys_print("Press any key to return...");
    sys_getc();
}

int main(void) {
    int running = 1;
    int argc = sys_argc();

    text_len = 0;
    text_buf[0] = 0;
    cut_len = 0;
    cut_buf[0] = 0;
    cur_pos = 0;
    scroll_y = 0;
    scroll_x = 0;
    modified = 0;
    blink_on = 1;
    filename[0] = 0;
    status_msg[0] = 0;
    search_str[0] = 0;

    if (argc >= 2) {
        char *arg1 = sys_argv(1);
        if (arg1 && arg1[0]) {
            my_strcpy(filename, arg1);
            int r = sys_readfile(filename, text_buf, MAX_TEXT - 1);
            if (r >= 0) {
                text_len = r;
                text_buf[text_len] = 0;
                char *sp = append_str(status_msg, "[ Read ");
                sp = append_int(sp, count_lines());
                append_str(sp, " lines ]");
            } else {
                my_strcpy(status_msg, "[ New File ]");
            }
        } else {
            my_strcpy(status_msg, "[ New Buffer ]");
        }
    } else {
        my_strcpy(status_msg, "[ New Buffer ]");
    }

    while (running) {
        blink_on = 1;
        render();
        int k = sys_getc();
        status_msg[0] = 0;

        if (k == CTRL_X) {
            if (!modified) {
                running = 0;
            } else {
                my_strcpy(status_msg, "Save modified buffer? (Y/N/C)");
                blink_on = 0;
                render();
                k = sys_getc();
                if (k == 'y' || k == 'Y') {
                    do_save();
                    if (!modified) running = 0;
                } else if (k == 'n' || k == 'N') {
                    running = 0;
                } else {
                    my_strcpy(status_msg, "[ Cancelled ]");
                }
            }
        } else if (k == CTRL_O) {
            do_save();
        } else if (k == CTRL_G) {
            show_help();
        } else if (k == CTRL_R) {
            do_read_file();
        } else if (k == CTRL_W) {
            do_search();
        } else if (k == CTRL_K) {
            cut_line();
        } else if (k == CTRL_U) {
            paste_line();
        } else if (k == CTRL_C) {
            int r, c;
            get_cursor_rc(&r, &c);
            char *sp = append_str(status_msg, "line ");
            sp = append_int(sp, r + 1);
            sp = append_str(sp, "/");
            sp = append_int(sp, count_lines());
            sp = append_str(sp, ", col ");
            sp = append_int(sp, c + 1);
            sp = append_str(sp, ", char ");
            sp = append_int(sp, cur_pos);
            sp = append_str(sp, "/");
            append_int(sp, text_len);
        } else if (k == K_LEFT) {
            if (cur_pos > 0) cur_pos--;
        } else if (k == K_RIGHT) {
            if (cur_pos < text_len) cur_pos++;
        } else if (k == K_UP) {
            int r, c;
            get_cursor_rc(&r, &c);
            if (r > 0) move_to_rc(r - 1, c);
        } else if (k == K_DOWN) {
            int r, c;
            get_cursor_rc(&r, &c);
            move_to_rc(r + 1, c);
        } else if (k == K_HOME || k == CTRL_A) {
            cur_pos = line_start(cur_pos);
        } else if (k == K_END || k == CTRL_E) {
            cur_pos = line_end(cur_pos);
        } else if (k == K_PGUP || k == CTRL_Y) {
            int r, c;
            get_cursor_rc(&r, &c);
            r -= VIEW_ROWS;
            if (r < 0) r = 0;
            move_to_rc(r, c);
        } else if (k == K_PGDN || k == CTRL_V) {
            int r, c;
            get_cursor_rc(&r, &c);
            move_to_rc(r + VIEW_ROWS, c);
        } else if (k == 8) {
            if (cur_pos > 0) {
                cur_pos--;
                delete_char_at(cur_pos);
            }
        } else if (k == K_DEL) {
            delete_char_at(cur_pos);
        } else if (k == 13 || k == 10) {
            insert_char('\n');
        } else if (k == 9) {
            insert_char(' ');
            insert_char(' ');
            insert_char(' ');
            insert_char(' ');
        } else if (k >= 32 && k <= 126) {
            insert_char(k);
        }
    }

    sys_cls();
    return 0;
}