#include "milector/terminal.h"

#include <stdio.h>

#if defined(_WIN32)
#include <conio.h>
#include <io.h>
#include <windows.h>
#else
#include <sys/ioctl.h>
#include <termios.h>
#include <unistd.h>
#endif

static int last_char = 0;

int milector_terminal_is_interactive(void)
{
#if defined(_WIN32)
    return _isatty(_fileno(stdin)) != 0;
#else
    return isatty(STDIN_FILENO) != 0;
#endif
}

void milector_terminal_init(void)
{
#if defined(_WIN32)
    /*
     * La aplicacion emite texto en UTF-8; se configura la consola para que lo
     * interprete como tal (tildes, simbolos y emojis dejan de verse mal).
     */
    SetConsoleOutputCP(CP_UTF8);
    SetConsoleCP(CP_UTF8);

    HANDLE output = GetStdHandle(STD_OUTPUT_HANDLE);
    if (output != INVALID_HANDLE_VALUE)
    {
        DWORD mode = 0;
        if (GetConsoleMode(output, &mode))
        {
            SetConsoleMode(output,
                           mode | ENABLE_VIRTUAL_TERMINAL_PROCESSING);
        }
    }
#endif
}

void milector_terminal_shutdown(void)
{
}

int milector_terminal_last_char(void)
{
    return last_char;
}

void milector_terminal_clear(void)
{
    fflush(stdout);
#if defined(_WIN32)
    /*
     * En Windows se limpia con la API de consola: es mas fiable que las
     * secuencias ANSI, que algunos terminales no interpretan.
     */
    HANDLE output = GetStdHandle(STD_OUTPUT_HANDLE);
    CONSOLE_SCREEN_BUFFER_INFO info;
    if (output != INVALID_HANDLE_VALUE &&
            GetConsoleScreenBufferInfo(output, &info))
    {
        DWORD cells = (DWORD)info.dwSize.X * (DWORD)info.dwSize.Y;
        DWORD written = 0;
        COORD home = { 0, 0 };
        FillConsoleOutputCharacterA(output, ' ', cells, home, &written);
        FillConsoleOutputAttribute(output, info.wAttributes, cells, home,
                                   &written);
        SetConsoleCursorPosition(output, home);
        return;
    }
#endif
    printf("\x1b[2J\x1b[H");
}

void milector_terminal_home(void)
{
    printf("\x1b[H");
}

milector_error milector_terminal_size_get(milector_terminal_size *out)
{
    if (out == NULL)
    {
        return MILECTOR_ERR_INVALID_ARGUMENT;
    }

#if defined(_WIN32)
    HANDLE output = GetStdHandle(STD_OUTPUT_HANDLE);
    CONSOLE_SCREEN_BUFFER_INFO info;
    if (output != INVALID_HANDLE_VALUE &&
            GetConsoleScreenBufferInfo(output, &info))
    {
        out->columns = info.srWindow.Right - info.srWindow.Left + 1;
        out->rows = info.srWindow.Bottom - info.srWindow.Top + 1;
    }
    else
    {
        out->columns = 80;
        out->rows = 24;
    }
#else
    struct winsize window;
    if (ioctl(STDOUT_FILENO, TIOCGWINSZ, &window) == 0 &&
            window.ws_col > 0 && window.ws_row > 0)
    {
        out->columns = window.ws_col;
        out->rows = window.ws_row;
    }
    else
    {
        out->columns = 80;
        out->rows = 24;
    }
#endif

    if (out->columns <= 0)
    {
        out->columns = 80;
    }
    if (out->rows <= 0)
    {
        out->rows = 24;
    }
    return MILECTOR_OK;
}

static milector_key key_from_byte(int c)
{
    switch (c)
    {
    case '\r':
    case '\n':
        return MILECTOR_KEY_ENTER;
    case '\b':
    case 127:
        return MILECTOR_KEY_BACKSPACE;
    case 27:
        return MILECTOR_KEY_ESCAPE;
    case 0:
        return MILECTOR_KEY_NONE;
    default:
        last_char = c;
        return MILECTOR_KEY_CHAR;
    }
}

#if defined(_WIN32)

milector_key milector_terminal_read_key(void)
{
    int c = _getch();
    if (c < 0)
    {
        return MILECTOR_KEY_EOF;
    }
    if (c == 0 || c == 224)
    {
        int code = _getch();
        if (code < 0)
        {
            return MILECTOR_KEY_EOF;
        }
        switch (code)
        {
        case 72:
            return MILECTOR_KEY_UP;
        case 80:
            return MILECTOR_KEY_DOWN;
        case 75:
            return MILECTOR_KEY_LEFT;
        case 77:
            return MILECTOR_KEY_RIGHT;
        case 71:
            return MILECTOR_KEY_HOME;
        case 79:
            return MILECTOR_KEY_END;
        case 73:
            return MILECTOR_KEY_PAGE_UP;
        case 81:
            return MILECTOR_KEY_PAGE_DOWN;
        case 83:
            return MILECTOR_KEY_DELETE;
        default:
            return MILECTOR_KEY_UNKNOWN;
        }
    }
    return key_from_byte(c);
}

#else

static void set_raw_mode(const struct termios *saved, int vmin, int vtime)
{
    struct termios raw = *saved;
    raw.c_lflag &= ~(tcflag_t)(ICANON | ECHO);
    raw.c_cc[VMIN] = (cc_t)vmin;
    raw.c_cc[VTIME] = (cc_t)vtime;
    tcsetattr(STDIN_FILENO, TCSANOW, &raw);
}

milector_key milector_terminal_read_key(void)
{
    struct termios saved;
    if (tcgetattr(STDIN_FILENO, &saved) != 0)
    {
        return MILECTOR_KEY_UNKNOWN;
    }

    set_raw_mode(&saved, 1, 0);
    unsigned char c = 0;
    ssize_t n = read(STDIN_FILENO, &c, 1);
    if (n <= 0)
    {
        tcsetattr(STDIN_FILENO, TCSANOW, &saved);
        return MILECTOR_KEY_EOF;
    }

    milector_key key = MILECTOR_KEY_UNKNOWN;
    if (n == 1)
    {
        if (c == 27)
        {
            set_raw_mode(&saved, 0, 2); /* espera la secuencia ANSI */
            unsigned char first = 0;
            unsigned char second = 0;
            if (read(STDIN_FILENO, &first, 1) == 1 && first == '[')
            {
                if (read(STDIN_FILENO, &second, 1) == 1)
                {
                    switch (second)
                    {
                    case 'A':
                        key = MILECTOR_KEY_UP;
                        break;
                    case 'B':
                        key = MILECTOR_KEY_DOWN;
                        break;
                    case 'C':
                        key = MILECTOR_KEY_RIGHT;
                        break;
                    case 'D':
                        key = MILECTOR_KEY_LEFT;
                        break;
                    case 'H':
                        key = MILECTOR_KEY_HOME;
                        break;
                    case 'F':
                        key = MILECTOR_KEY_END;
                        break;
                    case '5':
                        key = MILECTOR_KEY_PAGE_UP;
                        break;
                    case '6':
                        key = MILECTOR_KEY_PAGE_DOWN;
                        break;
                    case '3':
                    {
                        unsigned char tilde = 0;
                        if (read(STDIN_FILENO, &tilde, 1) == 1 && tilde == '~')
                        {
                            key = MILECTOR_KEY_DELETE;
                        }
                        else
                        {
                            key = MILECTOR_KEY_UNKNOWN;
                        }
                        break;
                    }
                    default:
                        key = MILECTOR_KEY_UNKNOWN;
                        break;
                    }
                }
            }
            else
            {
                key = MILECTOR_KEY_ESCAPE;
            }
        }
        else
        {
            key = key_from_byte(c);
        }
    }

    tcsetattr(STDIN_FILENO, TCSANOW, &saved);
    return key;
}

#endif /* _WIN32 */
