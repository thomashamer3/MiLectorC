#include <stdio.h>

#include "milector/error.h"
#include "milector/library.h"
#include "milector/tui.h"

int main(void)
{
    milector_library library;
    milector_error err = milector_library_open(&library);
    if (err != MILECTOR_OK)
    {
        fprintf(stderr, "Error: %s\n", milector_error_message(err));
        return 1;
    }

    err = milector_tui_run(&library);
    milector_library_close(&library);
    return err == MILECTOR_OK ? 0 : 1;
}
