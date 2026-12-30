/* PongoCAD never asks dwg2dxf for a binary file, and the code that writes one is a quarter of the program. */
#include "config.h"
#include "bits.h"
#include "dwg.h"
#include "out_dxf.h"

int dwg_write_dxfb(Bit_Chain* restrict dat, Dwg_Data* restrict dwg) {
    (void)dat;
    (void)dwg;
    return DWG_ERR_NOTYETSUPPORTED;
}
