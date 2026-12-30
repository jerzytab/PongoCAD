/* pongocad-dwg <in.dwg> <out.dxf> or <in.dxf> <out.dwg>: what dwg2dxf and dxf2dwg of LibreDWG do, in one program.
   The result is 0 when the file was written. Nothing is freed: the program ends at once. */
#include "config.h"

#include "bits.h"
#include "common.h"
#include "dwg.h"
#include "out_dxf.h"

#include <stdio.h>
#include <string.h>

static int endsWith(const char* text, const char* end) {
    const size_t length = strlen(text);
    return length >= strlen(end) && strcmp(text + length - strlen(end), end) == 0;
}

static int toDxf(const char* in, const char* out) {
    static Dwg_Data dwg;
    Bit_Chain dat = {0};
    int error = dwg_read_file(in, &dwg);
    if (error >= DWG_ERR_CRITICAL) {
        return error;
    }
    dat.version = dwg.header.version;
    dat.from_version = dwg.header.from_version;
    dat.fh = fopen(out, "wb");
    if (!dat.fh) {
        return DWG_ERR_IOERROR;
    }
    error = dwg_write_dxf(&dat, &dwg);
    return fclose(dat.fh) == 0 ? error : DWG_ERR_IOERROR;
}

/* AutoCAD numbers nameless blocks itself: in a DWG those of all dimensions are "*D". Only the blocks of tables keep
   their numbers, by which LibreDWG finds them when it reads the file again. */
static void withoutNumber(BITCODE_T name) {
    if (name && name->width == 1 && name->len > 2 && name->str[0] == '*' && name->str[1] != 'T' && name->str[2] >= '0' && name->str[2] <= '9') {
        name->str[2] = '\0';
        name->len = 2;
        name->flags = 0;
    }
}

static void leaveOutNumbers(Dwg_Data* dwg) {
    for (BITCODE_BL i = 0; i < dwg->num_objects; ++i) {
        const Dwg_Object* object = &dwg->object[i];
        if (object->fixedtype == DWG_TYPE_BLOCK_HEADER) {
            withoutNumber(object->tio.object->tio.BLOCK_HEADER->name);
        } else if (object->fixedtype == DWG_TYPE_BLOCK) {
            withoutNumber(object->tio.entity->tio.BLOCK->name);
        }
    }
}

/* As AutoCAD 2004: it refuses the later formats that LibreDWG writes, and the earlier ones have no true colours. */
static int toDwg(const char* in, const char* out) {
    static Dwg_Data dwg;
    int error;
    dwg.header.version = R_2004;
    error = dxf_read_file(in, &dwg);
    if (error >= DWG_ERR_CRITICAL) {
        return error;
    }
    dwg.header.version = R_2004;
    if (dwg.header.from_version == R_INVALID) {
        dwg.header.from_version = R_2004;
    }
    leaveOutNumbers(&dwg);
    return dwg_write_file(out, &dwg);
}

int main(int argc, char* argv[]) {
    if (argc != 3) {
        fprintf(stderr, "Usage: pongocad-dwg <in.dwg> <out.dxf>\n       pongocad-dwg <in.dxf> <out.dwg>\n");
        return 2;
    }
    return (endsWith(argv[1], ".dxf") ? toDwg(argv[1], argv[2]) : toDxf(argv[1], argv[2])) >= DWG_ERR_CRITICAL ? 1 : 0;
}
