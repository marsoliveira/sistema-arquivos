#include <stdlib.h>
#include <fcntl.h>

__attribute__((constructor)) static void usarModoBinario(void)
{
    _set_fmode(_O_BINARY);
}