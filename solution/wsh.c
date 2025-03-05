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
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>

#include "utils.h"

#ifdef DEBUG
#define DEBUG_PRINT(msg, ...) \
    fprintf(stderr, "[DEBUG] " msg "\n", ##__VA_ARGS__)
#else
#define DEBUG_PRINT(msg, ...)
#endif

char prompt[] = "wsh> "; /* prompt */
char cwd[MAXLINE];       /* current working directory */

/** @brief stores the return value of the last command */
int ret;

struct EnhancedLinkedList *local_var;

/* Print an application error message (does not exit) */
void AppError(const char *msg) {
    if (msg) {
        fprintf(stderr, "%s\n", msg);
    }
}

void NonRecoverableError(const char *msg) {
    if (msg) {
        fprintf(stderr, "%s\n", msg);
    }
    CleanUpGlobalVal();
    _exit(-1);
}

// This is just basic string parsing, some of the things not handled are
// mentioned as TODOs*/ Exits currently do not return the correct value
// according to the spec, so you will need to change the parameter when
// appropriate*/ Some helper functions available to you but currently not
// reachable: char *do_variable_substitution(const char *command) char
// *replaceCommandSubstitution(const char *command) print_ps_header (also
// provides how to print ps entries as HINT)
int main(int argc, char **argv) {
    ret = 0;

    local_var =
        (struct EnhancedLinkedList *)malloc(sizeof(struct EnhancedLinkedList));
    if (local_var == NULL) {
        perror("malloc");
        exit(-1);
    }
    local_var->next_ = NULL;
    local_var->key_ = NULL;
    local_var->val_ = NULL;

    CheckParams(argv, argc);
    setenv("PATH", "/bin", 1);
    if (argc == 1) {
        InteractiveMain();
    } else {
        BatchMain(argv[1]);
    }

    return 0; /* Not reached */
}

void InteractiveMain(void) {
    if (!getcwd(cwd, MAXLINE)) {
        perror("getcwd");
        CleanUpGlobalVal();
        exit(-1);
    }
    while (1) {
        printf("%s", prompt);
        fflush(stdout);

        char cmdline[MAXLINE];
        if (fgets(cmdline, MAXLINE, stdin) == NULL) {
            if (ferror(stdin)) {
                AppError("fgets error");
            }
            if (feof(stdin)) {
                CleanUpGlobalVal();
                exit(ret);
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
        CleanUpGlobalVal();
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
    CleanUpGlobalVal();
    exit(0);
    return 0;
}

/* Evaluate a command line */
void Eval(char *cmd) {
    char cmdline[MAXLINE];
    snprintf(cmdline, MAXLINE, "%s", cmd);
    if (NeedSubstitution(cmd)) {
        char *tmp = DoVariableSubstitution(cmdline);
        memcpy(cmdline, tmp, MAXLINE);
        free((void *)tmp);
    }
    DEBUG_PRINT("cmdline: %s", cmdline);

    /* If the command contains a pipe, handle it separately */
    if (strchr(cmdline, '|') != NULL) {
        EvalPipe(cmdline);
        return;
    }

    char *argv[MAXARGS];
    int argc = 0;
    ParselineNoSubst(cmdline, argv, &argc);

    if (argc == 0) {
        FreeArgv(argv, argc);
        return;
    }

    // TODO: Substitution of variables and command substitutions

    // Handle built-in commands
    if (strcmp(argv[0], "exit") == 0) {
        if (argc == 1) {
            FreeArgv(argv, argc);
            CleanUpGlobalVal();
            exit(ret);
        } else {
            FreeArgv(argv, argc);
            const char *msg = "Incorrect usage of exit. Usage: exit";
            AppError(msg);
            ret = -1;
            return;
        }
    }
    if (strcmp(argv[0], "export") == 0) {
        if (argc == 2) {
            if (SetEnvVar(argv[1]) == EXIT_SUCCESS) {
                ret = EXIT_SUCCESS;
            } else {
                ret = EXIT_FAILURE;
            }
        } else {
            const char *msg =
                "Incorrect usage of export. Usage: export "
                "{VariableName}={VariableValue}";
            AppError(msg);
            ret = EXIT_FAILURE;
        }
        FreeArgv(argv, argc);
        return;
    }
    if (strcmp(argv[0], "local") == 0) {
        if (argc == 2) {
            if (InsertLocalVar(local_var, argv[1]) == 0) {
                ret = EXIT_SUCCESS;
            } else {
                ret = EXIT_FAILURE;
            }
        } else {
            const char *msg =
                "Incorrect usage of local. Usage: local "
                "{VariableName}={VariableValue}";
            AppError(msg);
            ret = EXIT_FAILURE;
        }
        FreeArgv(argv, argc);
        return;
    }
    if (strcmp(argv[0], "vars") == 0) {
        PrintLocalVal(local_var);
        ret = EXIT_SUCCESS;
        FreeArgv(argv, argc);
        return;
    }
    if (strcmp(argv[0], "ls") == 0) {
        ListCurrDir();
        FreeArgv(argv, argc);
        return;
    }
    if (strcmp(argv[0], "ps") == 0) {
        PrintPsHeader();
        PrintProcessStat();
        FreeArgv(argv, argc);
        return;
    }

    // Execute the command
    pid_t pid = fork();
    if (pid == 0) {
        CleanUpGlobalVal();
        local_var = (struct EnhancedLinkedList *)malloc(
            sizeof(struct EnhancedLinkedList));
        if (local_var == NULL) {
            perror("malloc");
            _exit(-1);
        }
        local_var->next_ = NULL;
        local_var->key_ = NULL;
        local_var->val_ = NULL;
        if (strchr(argv[0], '/') != NULL) {    // is a path
            if (access(argv[0], X_OK) == 0) {  // relative path or absolute path
                execv(argv[0], argv);
            }
        } else if (getenv("PATH") == NULL) {  // PATH variable is empty
            const char *msg = "PATH not set";
            FreeArgv(argv, argc);
            NonRecoverableError(msg);
        } else {  // search in PATH
            char *path = GetPath(argv[0]);
            if (path == NULL) {
                const char *msg = "Command not found or not executable";
                FreeArgv(argv, argc);
                NonRecoverableError(msg);
            }
            execv(path, argv);
        }
        perror("execv");
        _exit(-1);
    } else if (pid > 0) {
        int status;
        pid_t child_pid = waitpid(pid, &status, 0);

        if (child_pid == -1) {
            perror("waitpid");
            ret = EXIT_FAILURE;
        } else if (WIFEXITED(status)) {
            ret = WEXITSTATUS(status);
        } else {
            ret = EXIT_FAILURE;
        }
    } else {
        perror("fork");
        ret = EXIT_FAILURE;
    }

    FreeArgv(argv, argc);
}

/* basic check to verify we have at most 2 arguments */
void CheckParams(char **argv, int argc) {
    (void)argv;
    if (argc > 2) {
        printf("Usage: wsh or wsh script.wsh \n");
        printf("No arguments allowed.\n");
        _exit(-1);
    }
}

/* Evaluate a command line that contains a pipe */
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
        if (commands[num_commands - 1] == NULL) {
            perror("strdup");
            for (int i = 0; i < num_commands - 1; i++) {
                free(commands[i]);
            }
            _exit(-1);
        }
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
            _exit(-1);
        }
    }

    /* Now you have commands in argv_list[i][0] and their arg list in
     * argv_list[i] */
    DEBUG_PRINT("%d commands", num_commands);
    pid_t pids[num_commands];
    for (int i = 0; i < num_commands; i++) {
        pids[i] = -1;
    }
    for (int i = 0; i < num_commands; ++i) {
        int in_fd = i == 0 ? -1 : pipefds[(i - 1) * 2];
        int out_fd = i == num_commands - 1 ? -1 : pipefds[(i * 2) + 1];
        int pid = ExecPipe(argv_list[i], in_fd, out_fd, pipefds,
                           2 * (num_commands - 1));

        if (pid == -1) {
            ret = EXIT_FAILURE;
            for (int j = 0; j < 2 * (num_commands - 1); j++) {
                close(pipefds[j]);
            }
            for (int j = 0; j < num_commands; j++) {
                FreeArgv(argv_list[j], argc_list[j]);
                free((void *)argv_list[j]);
            }
            return;
        }
        pids[i] = pid;

        if (in_fd != -1) {
            close(pipefds[(i - 1) * 2]);
        }
        if (out_fd != -1) {
            close(pipefds[(i * 2) + 1]);
        }
    }

    /* Wait for all children to finish */
    for (int i = 0; i < num_commands; i++) {
        int status;
        pid_t child_pid = waitpid(pids[i], &status, 0);
        if (child_pid == -1) {
            continue;
        }
        if (WIFEXITED(status)) {
            ret = WEXITSTATUS(status);
        } else {
            ret = EXIT_FAILURE;
        }
    }

    /* close all pipe file descriptors */
    for (int i = 0; i < 2 * (num_commands - 1); i++) {
        close(pipefds[i]);
    }

    for (int i = 0; i < num_commands; i++) {
        FreeArgv(argv_list[i], argc_list[i]);
        free((void *)argv_list[i]);
    }
}

int ExecPipe(char **argv, const int in_fd, const int out_fd, int *pipefds,
             int num_fds) {
    pid_t pid = fork();

    if (pid == 0) {
        CleanUpGlobalVal();
        local_var = (struct EnhancedLinkedList *)malloc(
            sizeof(struct EnhancedLinkedList));
        if (local_var == NULL) {
            perror("malloc");
            _exit(-1);
        }
        local_var->next_ = NULL;
        local_var->key_ = NULL;
        local_var->val_ = NULL;
        if (in_fd != -1) {
            if (dup2(in_fd, STDIN_FILENO) == -1) {
                perror("dup2");
                _exit(-1);
            }
        }

        if (out_fd != -1) {
            if (dup2(out_fd, STDOUT_FILENO) == -1) {
                perror("dup2");
                _exit(-1);
            }
        }

        for (int i = 0; i < num_fds; i++) {
            close(pipefds[i]);
        }

        if (strchr(argv[0], '/') != NULL) {
            if (access(argv[0], X_OK) == 0) {  // relative path
                execv(argv[0], argv);
            }
        } else if (getenv("PATH") == NULL) {
            const char *msg = "PATH not set";
            NonRecoverableError(msg);
        } else {  // search in PATH
            char *path = GetPath(argv[0]);
            if (path == NULL) {
                const char *msg = "Command not found or not executable";
                NonRecoverableError(msg);
            }
            execv(path, argv);
        }
        perror("execv");
        _exit(-1);
    } else if (pid > 0) {
        return pid;
    }
    perror("fork");
    return -1;
}

/**
 * Runs the given sub_cmd string through Eval() and returns the
 * entire stdout of that subcommand as a newly allocated string.
 * If something fails, returns NULL.
 *
 * The caller is responsible for free()ing the returned string.
 */
static char *CaptureSubCommandOutput(const char *sub_cmd) {
    int pipefd[2];
    if (pipe(pipefd) < 0) {
        perror("pipe");
        _exit(-1);
    }

    pid_t pid = fork();
    if (pid < 0) {
        perror("fork");
        close(pipefd[0]);
        close(pipefd[1]);
        _exit(-1);
    }

    if (pid == 0) {
        CleanUpGlobalVal();
        local_var = (struct EnhancedLinkedList *)malloc(
            sizeof(struct EnhancedLinkedList));
        if (local_var == NULL) {
            perror("malloc");
            _exit(-1);
        }
        local_var->next_ = NULL;
        local_var->key_ = NULL;
        local_var->val_ = NULL;
        close(pipefd[0]);
        if (dup2(pipefd[1], STDOUT_FILENO) == -1) {
            perror("dup2");
            _exit(-1);
        }
        close(pipefd[1]);

        Eval((char *)sub_cmd);

        _exit(ret);
    }

    close(pipefd[1]);
    char buffer[MAXLINE];
    ssize_t nread = 0;
    size_t total_len = 0;
    size_t cap = MAXLINE;
    char *output = (char *)malloc(cap);
    if (!output) {
        close(pipefd[0]);
        perror("malloc");
        _exit(-1);
    }
    output[0] = '\0';

    while ((nread = read(pipefd[0], buffer, sizeof(buffer) - 1)) > 0) {
        buffer[nread] = '\0';
        size_t needed = total_len + nread + 1;
        if (needed > cap) {
            cap = needed * 2;
            char *tmp = realloc(output, cap);
            if (!tmp) {
                free(output);
                close(pipefd[0]);
                perror("realloc");
                _exit(-1);
            }
            output = tmp;
        }
        memcpy(output + total_len, buffer, nread + 1);
        total_len += nread;
    }
    close(pipefd[0]);

    int status;
    waitpid(pid, &status, 0);
    if (WIFEXITED(status)) {
        ret = WEXITSTATUS(status);
    } else {
        ret = EXIT_FAILURE;
    }

    if (total_len > 0 && output[total_len - 1] == '\n') {
        output[total_len - 1] = '\0';
    }

    return output;
}

/* Replace variables of the form $VAR (skipping those starting with $(') */
char *DoVariableSubstitution(const char *command) {
    const char *delimiters = " \t";
    char *command_copy = ReplaceCommandSubstitution(command);
    DEBUG_PRINT("command_copy: %s", command_copy);
    if (!command_copy) {
        command_copy = strdup(command);
        if (!command_copy) {
            perror("strdup");
            _exit(-1);
        }
    }

    if (command_copy[strlen(command_copy) - 1] == '\n') {
        command_copy[strlen(command_copy) - 1] = '\0';
    }
    /* We work on a copy that is replaced gradually */
    char *current = (char *)malloc(MAXLINE);
    if (!current) {
        perror("malloc");
        _exit(-1);
    }
    char *ret_ptr = current;

    char *saveptr;
    char *token = strtok_r(command_copy, delimiters, &saveptr);
    while (token != NULL) {
        size_t token_len = strlen(token);
        DEBUG_PRINT("token: %s", token);
        if (token[0] == '$' && token_len > 1) {
            if (token[1] == '(') {
                snprintf(current, token_len + 1, "%s", token);
                current[token_len] = ' ';
                current += (token_len + 1);
            } else {
                /* Variable substitution with $ syntax */
                char *var_name = token + 1;
                char *env_ptr = getenv(var_name);
                char *val_ptr = GetLocalVar(local_var, var_name);

                if (env_ptr == NULL && val_ptr == NULL) {
                    token = strtok_r(NULL, delimiters, &saveptr);
                    continue;
                }

                // Environment variable takes precedence
                if (env_ptr != NULL) {
                    val_ptr = env_ptr;
                }

                snprintf(current, strlen(val_ptr) + 1, "%s", val_ptr);
                current[strlen(val_ptr)] = ' ';
                current += (strlen(val_ptr) + 1);
            }
        } else if (NeedSubstitution(token)) {
            char *sub_token = strstr(token, "$");
            char *val_ptr = GetLocalVar(local_var, sub_token + 1);
            char *env_ptr = getenv(sub_token + 1);

            if (val_ptr == NULL && env_ptr == NULL) {
                val_ptr = "";
            }

            // Environment variable takes precedence
            if (env_ptr != NULL) {
                val_ptr = env_ptr;
            }

            *sub_token = '\0';
            snprintf(current, strlen(token) + 1, "%s", token);
            current += (strlen(token));
            snprintf(current, strlen(val_ptr) + 1, "%s", val_ptr);
            current[strlen(val_ptr)] = ' ';
            current += strlen(val_ptr) + 1;
        } else {
            // No substitution needed
            snprintf(current, token_len + 1, "%s", token);
            current[token_len] = ' ';
            current += (token_len + 1);
        }
        token = strtok_r(NULL, delimiters, &saveptr);
    }
    *(current - 1) = '\0';
    free(command_copy);
    return ret_ptr;
}

/* Replace command substitutions of the form $(subcommand) recursively
  Returns null in case of any errors */
char *ReplaceCommandSubstitution(const char *command) {
    char *result = strdup(command);
    if (!result) {
        perror("strdup");
        _exit(-1);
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
            _exit(-1);
        }
        strncpy(sub_cmd, sub_start + 2, sub_len);
        sub_cmd[sub_len] = '\0';

        /* TODO: Execute the subcommand and capture its output */
        /* sub_cmd has the value of the innermost nested command */
        char *output = CaptureSubCommandOutput(sub_cmd);
        free(sub_cmd);

        if (!output) {
            free(result);
            return NULL;
        }

        /* Remove a trailing newline if present */
        size_t out_len = strlen(output);
        if (out_len > 0 && output[out_len - 1] == '\n') {
            output[out_len - 1] = '\0';
        }

        size_t prefix_len = sub_start - result;
        size_t output_len = strlen(output);
        size_t suffix_len = strlen(sub_end);
        size_t new_len = prefix_len + output_len + suffix_len + 1;
        char *new_result = (char *)malloc(new_len);  // NOLINT
        if (!new_result) {
            perror("malloc");
            _exit(-1);
        }
        memcpy(new_result, result, prefix_len);
        memcpy(new_result + prefix_len, output, output_len);  // NOLINT
        memcpy(new_result + prefix_len + output_len, sub_end, suffix_len + 1);
        free(output);
        free(result);
        result = new_result;
    }
    return result;
}

void ParselineNoSubst(const char *cmdline, char **argv, int *argc) {
    char *buf = strdup(cmdline);
    if (!buf) {
        perror("strdup");
        _exit(-1);
    }
    size_t len = strlen(buf);
    if (len > 0 && buf[len - 1] == '\n') {
        buf[len - 1] = ' ';
    } else {
        char *new_buf = realloc(buf, len + 2);
        if (!new_buf) {
            perror("realloc failed");
            _exit(-1);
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
                for (int i = 0; i < count; i++) {
                    free(argv[i]);
                }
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
        if (!argv[count - 1]) {
            perror("strdup");
            for (int i = 0; i < count; ++i) {
                free(argv[i]);
            }
            free(buf);
            _exit(-1);
        }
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
}

int SetEnvVar(const char *token) {
    char *buffer = strdup(token);
    if (!buffer) {
        perror("strdup");
        _exit(-1);
    }

    char *equal_sign = strchr(buffer, '=');

    if (equal_sign) {
        *equal_sign = '\0';
        char *key = buffer;
        char *val = equal_sign + 1;

        if (*val != '\0') {
            if (setenv(key, val, 1) != 0) {
                perror("setenv");
                free(buffer);
                _exit(-1);
            }
        } else {
            if (unsetenv(key) != 0) {
                perror("unsetenv");
                free(buffer);
                _exit(-1);
            }
        }
    } else {
        if (unsetenv(buffer) != 0) {
            perror("unsetenv");
            free(buffer);
            _exit(-1);
        }
    }
    free(buffer);
    return EXIT_SUCCESS;
}

void FreeArgv(char *argv[], int argc) {
    for (int i = 0; i < argc; i++) {
        if (argv[i]) {
            free(argv[i]);
        }
    }
}

int InsertLocalVar(struct EnhancedLinkedList *list, char *token) {
    if (*token == '=') {
        fprintf(stderr, "Invalid local variable\n");
        return 1;
    }

    char *equal_sign = strchr(token, '=');
    char *key = NULL;
    char *val = NULL;

    if (equal_sign) {
        *equal_sign = '\0';
        key = token;
        val = equal_sign + 1;
    } else {
        key = token;
        val = "";
    }

    struct EnhancedLinkedList *curr = list->next_;
    while (curr != NULL) {
        if (strcmp(key, curr->key_) == 0) {
            strncpy(curr->val_, val, MAXLINE - 1);
            curr->val_[MAXLINE - 1] = '\0';
            return 0;
        }
        curr = curr->next_;
    }

    struct EnhancedLinkedList *item = malloc(sizeof(struct EnhancedLinkedList));
    if (item == NULL) {
        perror("malloc");
        exit(-1);
    }
    item->next_ = NULL;
    item->key_ = (char *)malloc(MAXLINE);
    item->val_ = (char *)malloc(MAXLINE);
    if (item->key_ == NULL || item->val_ == NULL) {
        perror("malloc");
        exit(-1);
    }
    snprintf(item->key_, MAXLINE, "%s", key);
    snprintf(item->val_, MAXLINE, "%s", val);

    while (list->next_ != NULL) {
        list = list->next_;
    }
    list->next_ = item;

    return 0;
}

void PrintLocalVal(struct EnhancedLinkedList *list) {
    list = list->next_;
    while (list != NULL) {
        printf("%s=%s\n", list->key_, list->val_);
        list = list->next_;
    }
}

char *GetPath(char *commandName) {
    char *path_env = getenv("PATH");
    if (path_env == NULL) {
        return NULL;  // PATH environment variable not set
    }

    char *paths = strdup(path_env);
    if (paths == NULL) {
        perror("strdup");
        _exit(-1);
    }

    char *path = strtok(paths, ":");
    char *full_path = (char *)malloc(MAXLINE);
    if (full_path == NULL) {
        free(paths);
        perror("malloc");
        _exit(-1);
    }

    while (path != NULL) {
        snprintf(full_path, MAXLINE, "%s/%s", path, commandName);
        DEBUG_PRINT("path: %s", full_path);
        if (access(full_path, X_OK) == 0) {
            free(paths);
            return full_path;
        }
        path = strtok(NULL, ":");
    }

    free(paths);
    free(full_path);
    return NULL;  // No path found
}

bool DirNameIsNumber(const char *filename) {
    for (size_t i = 0; i < strlen(filename); ++i) {
        if (!isdigit(filename[i])) {
            return false;
        }
    }
    return true;
}

int PrintProcessStat(void) {
    const char *stat_dir = "/proc";

    DIR *dir = opendir(stat_dir);

    if (dir == NULL) {
        perror("opendir");
        _exit(-1);
    }

    struct dirent *entry;

    while ((entry = readdir(dir)) != NULL) {
        if (DirNameIsNumber(entry->d_name)) {
            char stat_path[MAXLINE];
            snprintf(stat_path, MAXLINE, "%s/%s/stat", stat_dir, entry->d_name);
            FILE *stat_file = fopen(stat_path, "r");
            if (stat_file == NULL) {
                NonRecoverableError("Error opening file");
            }

            int pid;
            int ppid;
            char state;
            char comm[MAXLINE];
            if (fscanf(stat_file, "%d %s %c %d", &pid, comm, &state, &ppid) !=
                4) {
                fclose(stat_file);
                continue;
            }
            fclose(stat_file);
            comm[strlen(comm) - 1] = '\0';

            printf("%*d %*d %*c %-*s\n", OUT_SPEC[0].width_, pid,
                   OUT_SPEC[1].width_, ppid, OUT_SPEC[2].width_, state,
                   OUT_SPEC[3].width_, comm + 1);
        }
    }
    closedir(dir);
    return EXIT_SUCCESS;
}

void CleanUpGlobalVal(void) { FreeLocalVal(local_var); }

void FreeLocalVal(struct EnhancedLinkedList *list) {
    struct EnhancedLinkedList *temp;
    while (list != NULL) {
        temp = list->next_;
        if (list->key_) {
            free((void *)list->key_);
        }
        if (list->val_) {
            free((void *)list->val_);
        }
        free((void *)list);
        list = temp;
    }
}
