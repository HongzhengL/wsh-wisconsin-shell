// Author:  Vojtech Aschenbrenner <asch@cs.wisc.edu>, Fall 2023
// Revised: John Shawger <shawgerj@cs.wisc.edu>, Spring 2024
// Revised: Vojtech Aschenbrenner <asch@cs.wisc.edu>, Fall 2024
// Revised: Leshna Balara <lbalara@cs.wisc.edu>, Spring 2025

#include "wsh.h"

#include <assert.h>
#include <ctype.h>
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>

#ifdef DEBUG
#define DEBUG_PRINT(msg, ...) printf("[DEBUG] " msg "\n", ##__VA_ARGS__)
#else
#define DEBUG_PRINT(msg, ...)
#endif

char prompt[] = "wsh> "; /* prompt */
char cwd[MAXLINE];       /* current working directory */

/* Print an application error message (does not exit) */
void AppError(char *msg) {
    if (msg) {
        fprintf(stderr, "%s\n", msg);
    }
}

void NonRecoverableError(char *msg) {
    if (msg) {
        fprintf(stderr, "%s\n", msg);
    }
    exit(-1);
}

// This is just basic string parsing, some of the things not handled are
// mentioned as TODOs*/ Exits currently do not return the correct value
// according to the spec, so you will need to change the parameter when
// appropriate*/ Some helper functions available to you but currently not
// reachable: char *do_variable_substitution(const char *command) char
// *replaceCommandSubstitution(const char *command) print_ps_header (also
// provides how to print ps entries as HINT)
int main(int argc, char **argv) {
    CheckParams(argv, argc);
    setenv("PATH", "/bin", 1);
    if (argc == 1) {
        InteractiveMain();
    } else {
        BatchMain(argv[1]);
    }

    return 0; /* Not reached */
}

/* TODO: Print prompt where appropriate */
void InteractiveMain(void) {
    if (!getcwd(cwd, MAXLINE)) {
        perror("getcwd");
        exit(-1);
    }
    while (1) {
        char cmdline[MAXLINE];
        if (fgets(cmdline, MAXLINE, stdin) == NULL) {
            if (ferror(stdin)) {
                AppError("fgets error");
            }
            if (feof(stdin)) {
                /* TODO: Handle end of file */
                continue;
            }
        }

        Eval(cmdline);
        fflush(stdout);
    }
}

/* Batch mode: read each line from the given script file */
int BatchMain(char *scriptFile) {
    FILE *file = fopen(scriptFile, "r");
    if (file == NULL) {
        perror("Error opening file");
        exit(-1);
    }

    char line[MAXLINE];
    while (fgets(line, MAXLINE, file) != NULL) {
        int length = strlen(line);
        if (length > 0 && line[length - 1] != '\n') {
            line[length] = '\n';
            line[length + 1] = '\0';
        }
        Eval(line);
    }

    fclose(file);
    exit(0);
    return 0;
}

/* Evaluate a command line */
/* TODO: Actual Evaluation */
void Eval(char *cmdline) {
    /* If the command contains a pipe, handle it separately */
    if (strchr(cmdline, '|') != NULL) {
        EvalPipe(cmdline);
        return;
    }

    /* you can invoke parseline_no_subst(const char *cmdline, char **argv, int
     *argc) for basic parsing with no substitutions*/
}

/* basic check to verify we have at most 2 arguments */
void CheckParams(char **argv, int argc) {
    (void)argv;
    if (argc > 2) {
        printf("Usage: wsh or wsh script.wsh \n");
        printf("No arguments allowed.\n");
        exit(-1);
    }
}

/* Evaluate a command line that contains a pipe */
/* TODO: The basic parsing in eval_pipe does not handle substitutions of any
 * kind */
void EvalPipe(char *cmdline) {
    /* Split the processed command line on '|' */
    char *commands[MAXARGS];
    int num_commands = 0;
    char *token = strtok(cmdline, "|");
    while (token != NULL && num_commands < MAXARGS) {
        while (*token == ' ') {
            token++; /* trim leading whitespace */
        }
        commands[num_commands++] = strdup(token);
        token = strtok(NULL, "|");
    }

    if (num_commands == 0) {
        AppError("No commands found");
        return;
    }

    /* For each pipeline segment, tokenize without re‑substitution */
    char **argv_list[MAXARGS];
    int argc_list[MAXARGS] = {0};  // Initialize all elements to 0
    for (int i = 0; i < num_commands; i++) {
        argv_list[i] = (char **)calloc(MAXARGS, sizeof(char *));
        ParselineNoSubst(commands[i], argv_list[i], &argc_list[i]);
        free(commands[i]);
        if (!argc_list[i]) {
            // Free the current argv_list[i] that failed
            free((void *)(argv_list[i]));

            // Free argv_list entries and their strings from previous iterations
            for (int j = 0; j < i; j++) {
                for (int k = 0; k < argc_list[j]; k++) {
                    free(argv_list[j][k]);
                }
                free((void *)(argv_list[j]));
            }

            // Free remaining command strings that weren't processed yet
            for (int j = i + 1; j < num_commands; j++) {
                free(commands[j]);
            }
            return;
        }
    }

    /* Create (num_commands-1) pipes */
    int pipefds[256];
    for (int i = 0; i < num_commands - 1; i++) {
        if (pipe(pipefds + (i * 2)) < 0) {
            perror("pipe");
            exit(-1);
        }
    }

    /* Now you have commands in argv_list[i][0] and their arg list in
     * argv_list[i] */
    /* TODO: Execute and handle the command when needed */

    /* close all pipe file descriptors */
    for (int i = 0; i < 2 * (num_commands - 1); i++) {
        close(pipefds[i]);
    }

    for (int i = 0; i < num_commands; i++) {
        free((void *)argv_list[i]);
    }
}

/* Replace variables of the form $VAR (skipping those starting with $(') */
char *DoVariableSubstitution(const char *command) {
    const char *delimiters = " \t\n=";
    char *command_copy = strdup(command);
    if (!command_copy) {
        perror("strdup");
        exit(-1);
    }
    /* We work on a copy that is replaced gradually */
    char *current = strdup(command);
    if (!current) {
        perror("strdup");
        exit(-1);
    }

    char *saveptr;
    char *token = strtok_r(command_copy, delimiters, &saveptr);
    while (token != NULL) {
        size_t token_len = strlen(token);
        if (token[0] == '$' && token_len > 1) {
            if (token[1] == '(') {
                /* Command substitution with $() syntax */
                char *subst = ReplaceCommandSubstitution(token);
                if (subst) {
                    // TODO: Replace token in current with subst
                    free(subst);
                }
            } else {
                /* Variable substitution with $ syntax */
                char *var_name = token + 1;
                char *var_value = getenv(var_name);
                if (var_value) {
                    // TODO: Replace token in current with var_value
                }
            }
        }
        token = strtok_r(NULL, delimiters, &saveptr);
    }
    free(command_copy);
    return current;
}

/* Replace command substitutions of the form $(subcommand) recursively
  Returns null in case of any errors */
char *ReplaceCommandSubstitution(const char *command) {
    char *result = strdup(command);
    if (!result) {
        perror("strdup");
        exit(-1);
    }

    char *sub_start;
    while ((sub_start = strstr(result, "$(")) != NULL) {
        char *sub_end = sub_start + 2;
        int paren_count = 1;
        while (*sub_end && paren_count > 0) {
            if (*sub_end == '(') {
                paren_count++;

            } else if (*sub_end == ')') {
                paren_count--;
            }
            sub_end++;
        }
        if (paren_count != 0) {
            AppError("Unmatched parentheses in command substitution");
            free(result);
            return NULL;
        }

        int sub_len = (sub_end - 1) - (sub_start + 2);
        char *sub_cmd = malloc(sub_len + 1);
        if (!sub_cmd) {
            perror("malloc");
            exit(-1);
        }
        strncpy(sub_cmd, sub_start + 2, sub_len);
        sub_cmd[sub_len] = '\0';

        /* TODO: Execute the subcommand and capture its output */
        /* sub_cmd has the value of the innermost nested command */
        char *output = "TODO";
        free(sub_cmd);

        /* Remove a trailing newline if present */
        size_t out_len = strlen(output);
        if (out_len > 0 && output[out_len - 1] == '\n') {
            output[out_len - 1] = '\0';
        }

        size_t prefix_len = sub_start - result;
        size_t output_len = strlen(output);
        size_t suffix_len = strlen(sub_end);
        size_t new_len = prefix_len + output_len + suffix_len + 1;
        char *new_result = malloc(new_len);
        if (!new_result) {
            perror("malloc");
            exit(-1);
        }
        memcpy(new_result, result, prefix_len);
        memcpy(new_result + prefix_len, output, output_len);
        memcpy(new_result + prefix_len + output_len, sub_end, suffix_len);
        new_result[new_len - 1] = '\0';
        free(result);
        result = new_result;
    }
    return result;
}

/* Tokenize without further substitution.
   This version now strdup()’s each token so that the returned argv tokens
   remain valid. */
void ParselineNoSubst(const char *cmdline, char **argv, int *argc) {
    char *buf = strdup(cmdline);
    if (!buf) {
        perror("strdup");
        exit(-1);
    }
    size_t len = strlen(buf);
    if (len > 0 && buf[len - 1] == '\n') {
        buf[len - 1] = ' ';
    } else {
        char *new_buf = realloc(buf, len + 2);
        if (!new_buf) {
            perror("realloc failed");
            exit(EXIT_FAILURE);
        }
        buf = new_buf;
        size_t curr_len = strlen(buf);
        if (curr_len + 2 <= len + 2) {
            strncpy(buf + curr_len, " ", 2);
        }
    }

    int count = 0;
    char *buffer_ptr = buf;
    while (*buffer_ptr && (*buffer_ptr == ' ')) {
        buffer_ptr++; /* skip leading spaces */
    }

    while (*buffer_ptr) {
        char *token_start = buffer_ptr;
        char *token;
        if (*buffer_ptr == '\'') {
            token_start = ++buffer_ptr;
            token = strchr(buffer_ptr, '\'');
            if (!token) {
                AppError("Missing closing quote");
                free(buf);
                return;
            }
            *token = '\0';
            buffer_ptr = token + 1;
        } else {
            token = strchr(buffer_ptr, ' ');
            if (!token) {
                break;
            }
            *token = '\0';
            buffer_ptr = token + 1;
        }
        argv[count++] = strdup(token_start);
        while (*buffer_ptr && (*buffer_ptr == ' ')) {
            buffer_ptr++;
        }
    }
    argv[count] = NULL;
    *argc = count;
    free(buf);
}

typedef struct {
    u_int16_t width_;
    const char *header_;
} ps_out_t;

static const ps_out_t OUT_SPEC[] = {
    {5, "PID"},
    {5, "PPID"},
    {1, "S"},
    {16, "CMD"},
};

/* Print the header with appropriate formatting for ps command */
void PrintPsHeader(void) {
    for (size_t i = 0; i < sizeof(OUT_SPEC) / sizeof(OUT_SPEC[0]); i++) {
        printf("%-*s ", OUT_SPEC[i].width_, OUT_SPEC[i].header_);
    }
    printf("\n");

    /* HINT: of how to print the actual entry
       printf("%*d %*d %*c %-*s\n",
             out_spec[0].width, pid, // pid is int
             out_spec[1].width, ppid, // ppid is int
             out_spec[2].width, state, // state is char
             out_spec[3].width, comm); // command is char array
    */
}
