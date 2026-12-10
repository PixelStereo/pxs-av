/* The C header compiles as C, and libpxs_av exports what it declares. */
#include <pxs/c/pxs_av.h>

int main(void)
{
    return pxs_av_api_version() == PXS_AV_API_VERSION && pxs_av_last_error() ? 0 : 1;
}
