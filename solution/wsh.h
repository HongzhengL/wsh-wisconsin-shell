// Author:  Vojtech Aschenbrenner <asch@cs.wisc.edu>, Fall 2023
// Revised: John Shawger <shawgerj@cs.wisc.edu>, Spring 2024
// Revised: Vojtech Aschenbrenner <asch@cs.wisc.edu>, Fall 2024
// Revised: Leshna Balara <lbalara@cs.wisc.edu>, Spring 2025

#ifndef WSH_H_
#define WSH_H_

#include <sys/types.h>

#define MAXLINE 1024 /* max line size */
#define MAXARGS 128  /* max args on a command line */

// /**
//  * Functions declarations, see .c file for description
//  */
void CheckParams(char **argv, int argc);
void InteractiveMain(void);
int BatchMain(char *scriptFile);
void Eval(char *cmdline);
void EvalPipe(char *cmdline);
char *DoVariableSubstitution(const char *command);
char *ReplaceCommandSubstitution(const char *command);
void ParselineNoSubst(const char *cmdline, char **argv, int *argc);
#endif
