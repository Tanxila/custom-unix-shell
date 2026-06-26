#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <fcntl.h>
#include <sys/wait.h>
#include <signal.h>

#define maximum_command_length 1024
#define maximum_arguments 64
#define maximum_history 100
#define maximum_pipes 10

char history[maximum_history][maximum_command_length];
int my_history_count = 0;
pid_t foreground_pid = 0;

void execute_given_commands(char *command);
void handle_all_pipes(char *command);
void parse_and_execute_function(char *command);
void execute_a_command(char *command);
void handle_given_redirections(char **args, int *counter_for_argument);
void add_to_current_history(const char *command);
void display_current_history();
void handle_sigint(int sig);

int main() {
    char command[maximum_command_length];
    
    // Set up signal handler for CTRL+C
    struct sigaction sa;
    sa.sa_handler = handle_sigint;
    sigemptyset(&sa.sa_mask);
    sa.sa_flags = SA_RESTART;
    
    if (sigaction(SIGINT, &sa, NULL) == -1) {
        perror("sigaction");
        exit(EXIT_FAILURE);
    }
    
    while (1) {
        printf("sh> ");
        fflush(stdout);
        

        if (fgets(command, maximum_command_length, stdin) == NULL) {

            printf("\nExiting shell...\n");
            break;
        }
        
        size_t my_len = strlen(command);
        if (my_len > 0 && command[my_len-1] == '\n') {
            command[my_len-1] = '\0';
        }
        
        if (strlen(command) == 0) {
            continue;
        }
        add_to_current_history(command);
        execute_given_commands(command);
    }
    
    return 0;
}

void add_to_current_history(const char *command) {
    if (my_history_count >= maximum_history) {
        for (int i = 1; i < maximum_history; i++) {
            strcpy(history[i-1], history[i]);
        }
        my_history_count = maximum_history - 1;
    }
    strcpy(history[my_history_count++], command);
}

void display_current_history() {
    for (int i = 0; i < my_history_count; i++) {
        printf("%d  %s\n", i + 1, history[i]);
    }
}

void execute_given_commands(char *command) {
    char *total_commands[maximum_arguments
];
    int my_command_count = 0;
    char *token = strtok(command, ";");
    while (token != NULL && my_command_count < maximum_arguments
) {
        total_commands[my_command_count++] = token;
        token = strtok(NULL, ";");
    }
    
    for (int i = 0; i < my_command_count; i++) {
        parse_and_execute_function(total_commands[i]);
    }
}

void parse_and_execute_function(char *command) {
    char *total_commands[maximum_arguments
];
    int my_command_count = 0;
    
    char *token = strtok(command, "&&");
    while (token != NULL && my_command_count < maximum_arguments
) {
        total_commands[my_command_count++] = token;
        token = strtok(NULL, "&&");
    }
    
    int status = 0;
    for (int i = 0; i < my_command_count; i++) {

        if (i > 0 && status != 0) {
            break;
        }
        

        if (strchr(total_commands[i], '|') != NULL) {
            handle_all_pipes(total_commands[i]);
        } else {
            execute_a_command(total_commands[i]);
        }
        

        status = WEXITSTATUS(status);
    }
}

void handle_all_pipes(char *command) {
    char *total_commands[maximum_pipes + 1];
    int my_command_count = 0;
    
    char *token = strtok(command, "|");
    while (token != NULL && my_command_count <= maximum_pipes) {

        while (*token == ' ') token++;
        total_commands[my_command_count++] = token;
        token = strtok(NULL, "|");
    }
    

    int my_pipes[maximum_pipes][2];
    for (int i = 0; i < my_command_count - 1; i++) {
        if (pipe(my_pipes[i]) == -1) {
            perror("pipe");
            return;
        }
    }
    
    for (int i = 0; i < my_command_count; i++) {
        pid_t pid = fork();
        
        if (pid == -1) {
            perror("fork");
            return;
        } else if (pid == 0) { 
            if (i > 0) {
                dup2(my_pipes[i-1][0], STDIN_FILENO);
            }
            
            if (i < my_command_count - 1) {
                dup2(my_pipes[i][1], STDOUT_FILENO);
            }
            
            for (int j = 0; j < my_command_count - 1; j++) {
                close(my_pipes[j][0]);
                close(my_pipes[j][1]);
            }
            
            execute_a_command(total_commands[i]);
            exit(EXIT_SUCCESS);
        }
    }
    

    for (int i = 0; i < my_command_count - 1; i++) {
        close(my_pipes[i][0]);
        close(my_pipes[i][1]);
    }
    
    for (int i = 0; i < my_command_count; i++) {
        wait(NULL);
    }
}

void execute_a_command(char *command) {
    char *args[maximum_arguments
];
    int counter_for_argument = 0;
    
    while (*command == ' ') command++;
    

    char *token = strtok(command, " \t");
    while (token != NULL && counter_for_argument < maximum_arguments
 - 1) {
        args[counter_for_argument++] = token;
        token = strtok(NULL, " \t");
    }
    args[counter_for_argument] = NULL;
    
    if (counter_for_argument == 0) {
        return;
    }
    

    if (strcmp(args[0], "exit") == 0) {
        printf("Exiting shell...\n");
        exit(EXIT_SUCCESS);
    } else if (strcmp(args[0], "cd") == 0) {
        if (counter_for_argument > 1) {
            if (chdir(args[1]) != 0) {
                perror("cd");
            }
        } else {

            chdir(getenv("HOME"));
        }
        return;
    } else if (strcmp(args[0], "history") == 0) {
        display_current_history();
        return;
    }
    
    pid_t pid = fork();
    
    if (pid == -1) {
        perror("fork");
        return;
    } else if (pid == 0) { 

        handle_given_redirections(args, &counter_for_argument);
        
        execvp(args[0], args);
        
        fprintf(stderr, "Error: Command not found: %s\n", args[0]);
        exit(EXIT_FAILURE);
    } else { 

        foreground_pid = pid;
        
        int status;
        waitpid(pid, &status, 0);
        
        foreground_pid = 0;
    }
}

void handle_given_redirections(char **args, int *counter_for_argument) {
    int i = 0;
    int in_fd = -1, out_fd = -1;
    int redirect_index = -1;
    
    while (i < *counter_for_argument) {
        if (strcmp(args[i], "<") == 0) {
            if (i + 1 < *counter_for_argument) {
                in_fd = open(args[i + 1], O_RDONLY);
                if (in_fd == -1) {
                    perror("open");
                    exit(EXIT_FAILURE);
                }
                dup2(in_fd, STDIN_FILENO);
                close(in_fd);
                
                redirect_index = i;
                i += 2;
            } else {
                fprintf(stderr, "Error: Missing filename for input redirection\n");
                exit(EXIT_FAILURE);
            }
        } else if (strcmp(args[i], ">") == 0) {
            if (i + 1 < *counter_for_argument) {
                out_fd = open(args[i + 1], O_WRONLY | O_CREAT | O_TRUNC, 0644);
                if (out_fd == -1) {
                    perror("open");
                    exit(EXIT_FAILURE);
                }
                dup2(out_fd, STDOUT_FILENO);
                close(out_fd);
                
                redirect_index = i;
                i += 2;
            } else {
                fprintf(stderr, "Error: Missing filename for output redirection\n");
                exit(EXIT_FAILURE);
            }
        } else if (strcmp(args[i], ">>") == 0) {
            if (i + 1 < *counter_for_argument) {
                out_fd = open(args[i + 1], O_WRONLY | O_CREAT | O_APPEND, 0644);
                if (out_fd == -1) {
                    perror("open");
                    exit(EXIT_FAILURE);
                }
                dup2(out_fd, STDOUT_FILENO);
                close(out_fd);
                
                redirect_index = i;
                i += 2;
            } else {
                fprintf(stderr, "Error: Missing filename for output redirection\n");
                exit(EXIT_FAILURE);
            }
        } else {
            i++;
        }
    }
    
    if (redirect_index != -1) {
        char *clean_args[maximum_arguments
    ];
        int clean_count = 0;
        
        for (i = 0; i < *counter_for_argument; i++) {
            if (strcmp(args[i], "<") == 0 || strcmp(args[i], ">") == 0 || strcmp(args[i], ">>") == 0) {
                i++; // 
            } else {
                clean_args[clean_count++] = args[i];
            }
        }
        
        for (i = 0; i < clean_count; i++) {
            args[i] = clean_args[i];
        }
        args[clean_count] = NULL;
        *counter_for_argument = clean_count;
    }
}

void handle_sigint(int sig) {
    if (foreground_pid > 0) {
        kill(foreground_pid, SIGINT);
    } else {
        printf("\n");
        fflush(stdout);
    }
}