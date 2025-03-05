#ifndef WSH_H_
#define WSH_H_

#include <sys/types.h>

#define MAXLINE 1024 /* max line size */
#define MAXARGS 128  /* max args on a command line */

struct EnhancedLinkedList {
    struct EnhancedLinkedList *next_;
    char *key_;
    char *val_;
};

void AppError(const char *msg);

/**
 * @brief Print an application error message and exit
 * 
 * Since this function might be called in a child process, it
 * uses _exit() instead of exit() to avoid flushing the output
 *
 * @param msg error message to print
 */
__attribute__((noreturn)) void NonRecoverableError(const char *msg);

void CheckParams(char **argv, int argc);

void InteractiveMain(void);

int BatchMain(char *scriptFile);

void Eval(char *cmdline);

void EvalPipe(char *cmdline);

int ExecPipe(char **argv, int in_fd, int out_fd, int *pipefds, int num_fds);

char *DoVariableSubstitution(const char *command);

char *ReplaceCommandSubstitution(const char *command);

void ParselineNoSubst(const char *cmdline, char **argv, int *argc);

void PrintPsHeader(void);

/**
 * @brief Sets an environment variable
 *
 * @param token The variable assignment string (e.g. "VAR=value")
 * @return int EXIT_SUCCESS on success, EXIT_FAILURE on failure
 */
int SetEnvVar(const char *token);

void FreeArgv(char *argv[], int argc);

/**
 * @brief Inserts or updates a local variable in the environment
 *
 * @param list The linked list storing local variables
 * @param token The variable assignment string (e.g. "VAR=value")
 * @return int 0 on success, 1 on failure
 */
int InsertLocalVar(struct EnhancedLinkedList *list, char *token);

/**
 * @brief Prints all local variables and their values
 *
 * @param list The linked list storing local variables
 */
void PrintLocalVal(struct EnhancedLinkedList *list);

/**
 * @brief Finds the full path of a command using PATH environment variable
 *
 * @param commandName The command name to search for
 * @return char* Full path if found, NULL otherwise
 */
char *GetPath(char *commandName);

int PrintProcessStat(void);

/**
 * @brief Frees memory allocated for local variables
 *
 * @param list The linked list storing local variables
 */
void FreeLocalVal(struct EnhancedLinkedList *list);

/**
 * @brief Clean up the global variable local_var
 * 
 */
void CleanUpGlobalVal(void);

#endif
