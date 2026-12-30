#include "pipeline.h"
#include "util.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void usage(void)
{
    printf("Usage:\n");
    printf("Devirtualize and dump bytecode to file:\n\t-dev -i <input> -o <output>\n\n");
    printf("Devirtualize and dump bytecode disassembly to file:\n\t-dis -i <input> -o <output>\n");
}

int main(int argc, char **argv)
{
    const char *command;
    const char *input_path;
    const char *output_path;
    unsigned char *data;
    size_t length;
    const char *code;
    char error[1024] = {0};
    Function *function;
    int ok;
    if (argc != 6 || strcmp(argv[2], "-i") != 0 || strcmp(argv[4], "-o") != 0) {
        usage();
        return 2;
    }
    command = argv[1];
    input_path = argv[3];
    output_path = argv[5];
    data = read_file(input_path, &length);
    if (!data) {
        printf("Invalid input path!\n");
        return 1;
    }
    if (strcmp(command, "-dev") != 0 && strcmp(command, "-dis") != 0) {
        printf("Invalid command!\n");
        free(data);
        return 2;
    }
    code = (const char *)data;
    if (length >= 3 && data[0] == 0xef && data[1] == 0xbb && data[2] == 0xbf)
        code += 3;
    function = deobfuscate_lua(code, error, sizeof(error));
    free(data);
    if (!function) {
        fprintf(stderr, "%s\n", error[0] ? error : "deobfuscation failed");
        return 1;
    }
    if (strcmp(command, "-dev") == 0) {
        ok = bytecode_serialize(function, output_path, error, sizeof(error));
    } else {
        char *text = bytecode_disassemble(function);
        ok = write_file(output_path, text, strlen(text));
        free(text);
        if (!ok)
            snprintf(error, sizeof(error), "could not write output file '%s'", output_path);
    }
    bytecode_free(function);
    if (!ok) {
        fprintf(stderr, "%s\n", error[0] ? error : "could not write output file");
        return 1;
    }
    return 0;
}
