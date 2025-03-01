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
int SetEnvVar(const char *token);
void FreeArgv(char *argv[], int argc);
int InsertLocalVar(struct EnhancedLinkedList *list, char *token);
void PrintLocalVal(struct EnhancedLinkedList *list);
char *GetPath(char *commandName);
int PrintProcessStat(void);
void FreeLocalVal(struct EnhancedLinkedList *list);
void CleanUpGlobalVal(void);
#endif
