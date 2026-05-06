#define _POSIX_C_SOURCE 200809L

#include <errno.h>
#include <signal.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <termios.h>
#include <time.h>
#include <unistd.h>

#include <sys/ioctl.h>

typedef struct {
    const char *author;
    const char *caption;
    const char *likes;
    const char *comments;
    const char *shares;
    const char *const *art;
    size_t art_lines;
} Post;

typedef struct {
    int rows;
    int cols;
} Screen;

static struct termios original_termios;
static bool raw_mode_enabled = false;
static volatile sig_atomic_t resized = 0;

static const char *const ramen_art[] = {
    "        .-''''''-.",
    "      .'  _    _  '.",
    "     /   (o)  (o)   \\",
    "    :        __      :",
    "    |   .-\"`  `\"-.   |",
    "    :  /  .----.  \\  :",
    "     \\ |  |~~~~|  | /",
    "      '.\\  '----'  /.'",
    "        '-.______.-'",
    "      hot noodle loop",
};

static const char *const city_art[] = {
    "       ||    ||       ||",
    "    ___||____||_______||___",
    "   | []  []  []  []  []  |",
    "   |  __    __    __     |",
    "   | |  |  |  |  |  | [] |",
    "   |_|__|__|__|__|__|____|",
    "      /\\       __       /\\",
    "     /  \\  ___/  \\___  /  \\",
    "    /____\\| neon rain |/____\\",
};

static const char *const cat_art[] = {
    "        /\\_/\\",
    "   ____/ o o \\",
    " /~____  =^= /",
    "(______)__m_m)",
    "",
    " keyboard supervisor",
    " status: judging build logs",
};

static const char *const space_art[] = {
    "          .        *",
    "    *        .        .",
    "        .-.",
    "       (   ).",
    "    . (___(__)",
    "      /  |  \\",
    "     /   |   \\",
    "   _/____|____\\_",
    "      terminal orbit",
};

static const char *const beach_art[] = {
    "          \\  |  /",
    "        `.  .-.  .'",
    "     --  (  `-'  )  --",
    "        .'  `-'  `.",
    "          /  |  \\",
    "",
    " ~ ~ ~ ~ ~ ~ ~ ~ ~ ~ ~",
    "   __/\\__      __/\\__",
    "  /      \\____/      \\",
};

static const Post posts[] = {
    {
        "@chef_shell",
        "I told the noodles to render in 24 fps.",
        "42.8K",
        "913",
        "7.1K",
        ramen_art,
        sizeof(ramen_art) / sizeof(ramen_art[0]),
    },
    {
        "@night_builds",
        "POV: your terminal discovered vertical video.",
        "88.0K",
        "2.4K",
        "10K",
        city_art,
        sizeof(city_art) / sizeof(city_art[0]),
    },
    {
        "@lintlord",
        "This post failed review for insufficient treats.",
        "19.3K",
        "406",
        "1.2K",
        cat_art,
        sizeof(cat_art) / sizeof(cat_art[0]),
    },
    {
        "@tiny_rocket",
        "Escape codes, but make it atmospheric.",
        "126K",
        "5.8K",
        "21K",
        space_art,
        sizeof(space_art) / sizeof(space_art[0]),
    },
    {
        "@sunset_tty",
        "No app store, no algorithm, just ANSI.",
        "67.4K",
        "1.1K",
        "9.9K",
        beach_art,
        sizeof(beach_art) / sizeof(beach_art[0]),
    },
};

static void die(const char *message)
{
    perror(message);
    exit(EXIT_FAILURE);
}

static void sleep_ms(long milliseconds)
{
    struct timespec ts;
    ts.tv_sec = milliseconds / 1000;
    ts.tv_nsec = (milliseconds % 1000) * 1000000L;

    while (nanosleep(&ts, &ts) == -1 && errno == EINTR) {
    }
}

#ifdef SIGWINCH
static void handle_resize(int signum)
{
    (void)signum;
    resized = 1;
}
#endif

static void disable_raw_mode(void)
{
    if (!raw_mode_enabled) {
        return;
    }

    tcsetattr(STDIN_FILENO, TCSAFLUSH, &original_termios);
    raw_mode_enabled = false;

    printf("\x1b[?25h\x1b[?1049l\x1b[0m");
    fflush(stdout);
}

static void enable_raw_mode(void)
{
    struct termios raw;

    if (tcgetattr(STDIN_FILENO, &original_termios) == -1) {
        die("tcgetattr");
    }

    raw = original_termios;
    raw.c_iflag &= (tcflag_t) ~(BRKINT | ICRNL | INPCK | ISTRIP | IXON);
    raw.c_oflag &= (tcflag_t) ~(OPOST);
    raw.c_cflag |= (CS8);
    raw.c_lflag &= (tcflag_t) ~(ECHO | ICANON | IEXTEN | ISIG);
    raw.c_cc[VMIN] = 0;
    raw.c_cc[VTIME] = 1;

    if (tcsetattr(STDIN_FILENO, TCSAFLUSH, &raw) == -1) {
        die("tcsetattr");
    }

    raw_mode_enabled = true;
    atexit(disable_raw_mode);

    printf("\x1b[?1049h\x1b[?25l\x1b[2J");
    fflush(stdout);
}

static Screen get_screen(void)
{
    struct winsize ws;

    if (ioctl(STDOUT_FILENO, TIOCGWINSZ, &ws) == -1 || ws.ws_col == 0) {
        Screen fallback = {24, 80};
        return fallback;
    }

    Screen screen = {(int)ws.ws_row, (int)ws.ws_col};
    return screen;
}

static void move_to(int row, int col)
{
    printf("\x1b[%d;%dH", row, col);
}

static void write_clipped(const char *text, int max_width)
{
    int written = 0;

    while (*text != '\0' && written < max_width) {
        putchar((unsigned char)*text);
        text++;
        written++;
    }
}

static void write_centered(int row, int cols, const char *text)
{
    int len = (int)strlen(text);
    int start = (cols - len) / 2 + 1;

    if (start < 1) {
        start = 1;
    }

    move_to(row, start);
    write_clipped(text, cols - start + 1);
}

static void write_left(int row, int col, int cols, const char *text)
{
    if (col > cols || row < 1) {
        return;
    }

    move_to(row, col);
    write_clipped(text, cols - col + 1);
}

static void draw_post(const Screen screen, size_t index, int y_offset)
{
    const Post *post = &posts[index];
    const int top = 2 + y_offset;
    const int meta_col = screen.cols > 58 ? screen.cols - 18 : screen.cols - 12;
    const int caption_row = screen.rows - 4 + y_offset;
    int art_start;

    if (screen.rows < 18 || screen.cols < 42) {
        write_centered(screen.rows / 2, screen.cols, "termtok needs at least 42x18");
        return;
    }

    if (y_offset == 0 && top >= 1 && top <= screen.rows) {
        write_centered(top, screen.cols, "TERMTOK");
    }
    art_start = top + 3;
    for (size_t i = 0; i < post->art_lines; i++) {
        int row = art_start + (int)i;

        if (row >= 1 && row <= screen.rows) {
            write_centered(row, screen.cols, post->art[i]);
        }
    }

    if (art_start + 1 >= 1 && art_start + 1 <= screen.rows) {
        write_left(art_start + 1, meta_col, screen.cols, "<3");
    }
    if (art_start + 2 >= 1 && art_start + 2 <= screen.rows) {
        write_left(art_start + 2, meta_col, screen.cols, post->likes);
    }
    if (art_start + 4 >= 1 && art_start + 4 <= screen.rows) {
        write_left(art_start + 4, meta_col, screen.cols, "[]");
    }
    if (art_start + 5 >= 1 && art_start + 5 <= screen.rows) {
        write_left(art_start + 5, meta_col, screen.cols, post->comments);
    }
    if (art_start + 7 >= 1 && art_start + 7 <= screen.rows) {
        write_left(art_start + 7, meta_col, screen.cols, "->");
    }
    if (art_start + 8 >= 1 && art_start + 8 <= screen.rows) {
        write_left(art_start + 8, meta_col, screen.cols, post->shares);
    }

    if (caption_row >= 1 && caption_row <= screen.rows) {
        write_left(caption_row, 4, screen.cols, post->author);
    }
    if (caption_row + 1 >= 1 && caption_row + 1 <= screen.rows) {
        write_left(caption_row + 1, 4, screen.cols, post->caption);
    }

    if (y_offset == 0) {
        move_to(screen.rows, 1);
        printf("\x1b[7m %zu/%zu \x1b[0m", index + 1, sizeof(posts) / sizeof(posts[0]));
    }
}

static void render_post(const Screen screen, size_t index, int y_offset)
{
    printf("\x1b[2J\x1b[H");
    draw_post(screen, index, y_offset);
    fflush(stdout);
}

static void animate_to(Screen screen, size_t from, size_t to, int direction)
{
    const int steps = 8;

    for (int step = 1; step <= steps; step++) {
        int offset = direction * (screen.rows * step / steps);
        int incoming = offset - direction * screen.rows;

        printf("\x1b[2J\x1b[H");
        draw_post(screen, from, offset);
        draw_post(screen, to, incoming);
        fflush(stdout);
        sleep_ms(18);
    }

    render_post(screen, to, 0);
}

static int read_key(void)
{
    char c;
    ssize_t nread = read(STDIN_FILENO, &c, 1);

    if (nread <= 0) {
        return 0;
    }

    if (c != '\x1b') {
        return c;
    }

    char seq[2];
    if (read(STDIN_FILENO, &seq[0], 1) != 1) {
        return '\x1b';
    }
    if (read(STDIN_FILENO, &seq[1], 1) != 1) {
        return '\x1b';
    }

    if (seq[0] == '[') {
        if (seq[1] == 'A') {
            return 'k';
        }
        if (seq[1] == 'B') {
            return 'j';
        }
    }

    return 0;
}

int main(void)
{
    const size_t post_count = sizeof(posts) / sizeof(posts[0]);
    size_t current = 0;
    Screen screen;

#ifdef SIGWINCH
    signal(SIGWINCH, handle_resize);
#endif
    enable_raw_mode();
    screen = get_screen();
    render_post(screen, current, 0);

    for (;;) {
        int key = read_key();

        if (resized) {
            screen = get_screen();
            resized = 0;
            render_post(screen, current, 0);
        }

        if (key == 'q' || key == '\x1b') {
            break;
        }

        if (key == 'j' || key == ' ' || key == '\r') {
            size_t next = (current + 1) % post_count;
            animate_to(screen, current, next, -1);
            current = next;
        } else if (key == 'k') {
            size_t previous = current == 0 ? post_count - 1 : current - 1;
            animate_to(screen, current, previous, 1);
            current = previous;
        }
    }

    return EXIT_SUCCESS;
}
