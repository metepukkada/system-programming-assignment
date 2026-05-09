#include <stdio.h>
#include <stdlib.h>
#include <string.h>

void print_usage() {
    printf("usage:\ntarsau -b <files...> [-o output.sau]\ntarsau -a <archive.sau> [output_directory]\n");
    exit(1);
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