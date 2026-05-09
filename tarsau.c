#define _GNU_SOURCE        /* needed for strdup, strtok_r */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <unistd.h>
#include <libgen.h>

#define MAX_INPUT_FILES   32
#define MAX_ARCHIVE_SIZE  (200 * 1024 * 1024)   /* 200 MB */
#define MAX_PATH_LEN      512
#define MAX_NAME_LEN      256
#define MAX_ENTRY_LEN     600   /* name(256) + comma + perms(10) + comma + size(20) + '|' + margin */
#define HEADER_SIZE_FIELD 10    /* first 10 bytes hold the header length as ASCII digits */

/* ---------- Helper functions ---------- */

void print_usage(void)
{
    printf("usage:\ntarsau -b <files...> [-o output.sau]\ntarsau -a <archive.sau> [output_directory]\n");
    exit(1);
}

/*
 * Returns 1 if every byte in the file is a printable ASCII character
 * (0x01-0x7F). Null bytes (0x00) and anything above 0x7F are rejected
 * because the assignment requires plain text input only.
 */
int is_ascii_file(const char *filepath)
{
    FILE *file = fopen(filepath, "rb");
    if (!file)
        return 0;

    int byte;
    while ((byte = fgetc(file)) != EOF) {
        /* null byte or value above 0x7F means not a plain ASCII text file */
        if (byte == 0x00 || byte > 0x7F) {
            fclose(file);
            return 0;
        }
    }
    fclose(file);
    return 1;
}

/*
 * Returns a heap-allocated copy of just the filename part of a path.
 * The caller is responsible for free()-ing the returned pointer.
 */
char *get_filename(const char *filepath)
{
    char *temp_copy = strdup(filepath);
    if (!temp_copy)
        return NULL;
    char *base = strdup(basename(temp_copy));
    free(temp_copy);
    return base;
}

/*
 * Appends an entry string to the header buffer, growing it with realloc.
 */
void append_to_header(char **header, size_t *header_len, const char *entry)
{
    size_t entry_len = strlen(entry);
    char *resized = realloc(*header, *header_len + entry_len + 1);
    if (!resized) {
        fprintf(stderr, "Memory allocation failed!\n");
        exit(1);
    }
    *header = resized;
    memcpy(*header + *header_len, entry, entry_len);
    *header_len += entry_len;
    (*header)[*header_len] = '\0';
}

/* ---------- Archive mode: -b ---------- */

void create_archive(int argc, char *argv[])
{
    char *output_file = "a.sau";
    char *input_files[MAX_INPUT_FILES];
    int   file_count = 0;

    /* Parse arguments */
    for (int i = 2; i < argc; i++) {
        if (strcmp(argv[i], "-o") == 0) {
            if (i + 1 >= argc) {
                fprintf(stderr, "A filename must follow the -o flag!\n");
                exit(1);
            }
            output_file = argv[++i];
        } else {
            if (file_count >= MAX_INPUT_FILES) {
                fprintf(stderr, "At most %d files can be archived!\n", MAX_INPUT_FILES);
                exit(1);
            }
            input_files[file_count++] = argv[i];
        }
    }

    if (file_count == 0)
        print_usage();

    /* Initialize header string; first character is always '|' */
    size_t header_len = 1;
    char  *header_str = malloc(2);
    if (!header_str) { fprintf(stderr, "Memory allocation failed!\n"); exit(1); }
    strcpy(header_str, "|");

    /* Payload holds concatenated file contents */
    char  *payload     = NULL;
    size_t total_size  = 0;

    for (int i = 0; i < file_count; i++) {
        const char *path = input_files[i];

        /* Reject non-ASCII files */
        if (!is_ascii_file(path)) {
            printf("%s input file format is incompatible!\n", path);
            free(header_str);
            free(payload);
            exit(1);
        }

        struct stat file_info;
        if (stat(path, &file_info) != 0) {
            printf("%s input file format is incompatible!\n", path);
            free(header_str);
            free(payload);
            exit(1);
        }

        /* Enforce the 200 MB total size limit */
        if (total_size + (size_t)file_info.st_size > MAX_ARCHIVE_SIZE) {
            fprintf(stderr, "Total file size exceeds the 200 MB limit!\n");
            free(header_str);
            free(payload);
            exit(1);
        }

        /* Read the file into the payload buffer */
        FILE *input = fopen(path, "rb");
        if (!input) {
            printf("%s input file format is incompatible!\n", path);
            free(header_str);
            free(payload);
            exit(1);
        }

        char *new_payload = realloc(payload, total_size + (size_t)file_info.st_size);
        if (!new_payload) {
            fprintf(stderr, "Memory allocation failed!\n");
            fclose(input);
            free(header_str);
            free(payload);
            exit(1);
        }
        payload = new_payload;

        size_t bytes_read = fread(payload + total_size, 1, (size_t)file_info.st_size, input);
        fclose(input);

        if (bytes_read != (size_t)file_info.st_size) {
            fprintf(stderr, "Could not read file: %s\n", path);
            free(header_str);
            free(payload);
            exit(1);
        }
        total_size += bytes_read;

        /* Build the header record: filename,permissions,size| */
        char *filename = get_filename(path);
        if (!filename) {
            fprintf(stderr, "Memory allocation failed!\n");
            free(header_str);
            free(payload);
            exit(1);
        }

        char entry[MAX_ENTRY_LEN];
        int  written = snprintf(entry, sizeof(entry),
                                "%s,%o,%zu|",
                                filename,
                                (unsigned int)(file_info.st_mode & 0777),
                                (size_t)file_info.st_size);
        free(filename);

        if (written < 0 || (size_t)written >= sizeof(entry)) {
            fprintf(stderr, "Filename is too long!\n");
            free(header_str);
            free(payload);
            exit(1);
        }

        append_to_header(&header_str, &header_len, entry);
    }

    /* Write the archive file */
    FILE *output = fopen(output_file, "wb");
    if (!output) {
        fprintf(stderr, "Cannot open output file: %s\n", output_file);
        free(header_str);
        free(payload);
        exit(1);
    }

    /* First 10 bytes: zero-padded header length */
    char size_field[HEADER_SIZE_FIELD + 1];
    snprintf(size_field, sizeof(size_field), "%010zu", header_len);
    fwrite(size_field, 1, HEADER_SIZE_FIELD, output);

    /* Header section */
    fwrite(header_str, 1, header_len, output);

    /* Payload section */
    if (payload && total_size > 0)
        fwrite(payload, 1, total_size, output);

    fclose(output);
    free(header_str);
    free(payload);

    printf("Archive created: %s\n", output_file);
}

/* ---------- Extract mode: -a ---------- */

void extract_archive(int argc, char *argv[])
{
    if (argc < 3)
        print_usage();

    const char *archive_path  = argv[2];
    const char *output_dir    = (argc > 3) ? argv[3] : ".";

    FILE *archive = fopen(archive_path, "rb");
    if (!archive) {
        printf("Archive file is inappropriate or corrupt!\n");
        exit(1);
    }

    /* Read the 10-byte header size field */
    char size_buf[HEADER_SIZE_FIELD + 1];
    memset(size_buf, 0, sizeof(size_buf));
    if (fread(size_buf, 1, HEADER_SIZE_FIELD, archive) != HEADER_SIZE_FIELD) {
        printf("Archive file is inappropriate or corrupt!\n");
        fclose(archive);
        exit(1);
    }

    size_t header_size = (size_t)atol(size_buf);
    if (header_size == 0 || header_size > MAX_ARCHIVE_SIZE) {
        printf("Archive file is inappropriate or corrupt!\n");
        fclose(archive);
        exit(1);
    }

    char *header_data = malloc(header_size + 1);
    if (!header_data) {
        fprintf(stderr, "Memory allocation failed!\n");
        fclose(archive);
        exit(1);
    }

    if (fread(header_data, 1, header_size, archive) != header_size) {
        printf("Archive file is inappropriate or corrupt!\n");
        free(header_data);
        fclose(archive);
        exit(1);
    }
    header_data[header_size] = '\0';

    /* Create the output directory if it does not exist */
    mkdir(output_dir, 0755);

    /* Data section starts right after the header */
    long data_offset = (long)(HEADER_SIZE_FIELD + header_size);

    /* Parse the header: |name,perms,size|name,perms,size|... */
    char *save_ptr;
    char *record = strtok_r(header_data + 1, "|", &save_ptr);

    while (record != NULL) {
        char   filename[MAX_NAME_LEN];
        char   perms_str[16];
        size_t file_size;

        /* Width-limited sscanf to prevent buffer overflow */
        if (sscanf(record,
                   "%255[^,],%15[^,],%zu",
                   filename, perms_str, &file_size) != 3) {
            /* Malformed record — skip it */
            record = strtok_r(NULL, "|", &save_ptr);
            continue;
        }

        /* Security: reject filenames containing ".." (path traversal) */
        if (strstr(filename, "..") != NULL) {
            fprintf(stderr, "Unsafe filename skipped: %s\n", filename);
            data_offset += (long)file_size;
            record = strtok_r(NULL, "|", &save_ptr);
            continue;
        }

        /* Build the destination path */
        char dest_path[MAX_PATH_LEN];
        int  written = snprintf(dest_path, sizeof(dest_path),
                                "%s/%s", output_dir, filename);
        if (written < 0 || (size_t)written >= sizeof(dest_path)) {
            fprintf(stderr, "Path too long, skipping: %s\n", filename);
            data_offset += (long)file_size;
            record = strtok_r(NULL, "|", &save_ptr);
            continue;
        }

        /* Seek to this file's data and read it */
        fseek(archive, data_offset, SEEK_SET);

        char *file_buf = malloc(file_size);
        if (!file_buf) {
            fprintf(stderr, "Memory allocation failed, skipping: %s\n", filename);
            data_offset += (long)file_size;
            record = strtok_r(NULL, "|", &save_ptr);
            continue;
        }

        size_t bytes_read = fread(file_buf, 1, file_size, archive);
        if (bytes_read != file_size) {
            fprintf(stderr, "Read error: %s\n", filename);
            free(file_buf);
            data_offset += (long)file_size;
            record = strtok_r(NULL, "|", &save_ptr);
            continue;
        }

        /* Write the extracted file */
        FILE *out_file = fopen(dest_path, "wb");
        if (out_file) {
            fwrite(file_buf, 1, file_size, out_file);
            fclose(out_file);

            /* Restore original permissions */
            mode_t perms = (mode_t)strtol(perms_str, NULL, 8);
            chmod(dest_path, perms);

            printf("Extracted: %s\n", dest_path);
        } else {
            fprintf(stderr, "Could not write file: %s\n", dest_path);
        }

        free(file_buf);
        data_offset += (long)file_size;

        record = strtok_r(NULL, "|", &save_ptr);
    }

    free(header_data);
    fclose(archive);
}

/* ---------- main ---------- */

int main(int argc, char *argv[])
{
    if (argc < 2)
        print_usage();

    if (strcmp(argv[1], "-b") == 0) {
        create_archive(argc, argv);
    } else if (strcmp(argv[1], "-a") == 0) {
        extract_archive(argc, argv);
    } else {
        print_usage();
    }

    return 0;
}