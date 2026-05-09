#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <libgen.h>

void print_usage() {
    printf("usage:\ntarsau -b <files...> [-o output.sau]\ntarsau -a <archive.sau> [output_directory]\n");
    exit(1);
}


static char *get_filename_only(const char *path) {
    char *tmp = strdup(path);
    char *base = basename(tmp);
    char *result = strdup(base);
    free(tmp);
    return result;
}

int is_ascii(const char *filename) {
    FILE *f = fopen(filename, "rb");
    if (!f) return 0;
    int c;
    while ((c = fgetc(f)) != EOF) {
        if (c > 127) { fclose(f); return 0; } // ASCII chars is between 0-127
    }
    fclose(f);
    return 1;
}

int main(int argc, char *argv[]) {
    if (argc < 2) print_usage();

    if (strcmp(argv[1], "-b") == 0) {
        printf("Arşivleme modu seçildi.\n");
    } else if (strcmp(argv[1], "-a") == 0) {
        printf("Açma modu seçildi.\n");
    } else {
        print_usage();
    }
    return 0;
}