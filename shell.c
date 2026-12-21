#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include <fcntl.h>
#include <sys/wait.h>
#include <errno.h>

#include "shell.h"


// keep accepting commands until exit or eof
int main(void)
{
    char line[INPUT_SIZE];
    char *words[MAX_ARGS];
    struct command command;

    int read_result;
    int word_count;


    // while true 
    while (1)
    {
        collect_background();

        printf("$> ");

        // show the prompt before waiting for input
        fflush(stdout);

        read_result = read_command(line);

        // if results are 0 break

        if (read_result == 0)
        {
            break;
        }

        // skip input that was too long
        if (read_result == -1)
        {
            continue;
        }

        // a background child may have finished while typing
        collect_background();

        word_count = split_command(line, words);

        // skip blank lines and rejected input
        if (word_count <= 0)
        {
            continue;
        }

        // only exit by itself closes the shell
        if (word_count == 1 && strcmp(words[0], "exit") == 0)
        {
            break;
        }

        if (parse_command(words, word_count, &command) == -1)
        {
            continue;
        }

        run_command(&command);
    }

    collect_background();

    return 0;
}


// read input and check that it fits in the array
int read_command(char line[])
{
    int character;

    if (fgets(line, INPUT_SIZE, stdin) == NULL)
    {
        if (ferror(stdin))


        {
            // error if commmand error 
            perror("reading command");
        }

        return 0;
    }

    // check for extra characters if there is no newline
    if (strchr(line, '\n') == NULL)
    {
        character = getchar();

        if (character != '\n' && character != EOF)
        {
            // discard the rest so it cannot become another command
            while (character != '\n' && character != EOF)
            {
                character = getchar();
            }

            fprintf(stderr, "command is too long\n");
            return -1;
        }
    }

    return 1;
}


// separate words using spaces and tabs
int split_command(char line[], char *words[])

{
    int word_count =  0;

    char *word;

    word = strtok(line, " \t\n");

    // while word is not empty 
    while (word != NULL)

    {
        // leave one spot for null

        if (word_count >= MAX_ARGS - 1)
        {
            fprintf(stderr, "too  many words in the command\n");
            return -1;
        }

        words[word_count] = word;
        word_count++;

        word = strtok(NULL, " \t\n");
    }

    words[word_count] = NULL;

    return word_count;
}


// check whether the word is a shell instruction
int is_operator(const char *word)

{
    if (strcmp(word, "<") == 0)

    {

        return 1;
    }

    if (strcmp(word, ">") == 0)
    {
        return 1;
    }



    if (strcmp(word, "&") == 0)
    {
        return 1;
    }

    return 0;
}


// separate arguments from redirection and background instructions
int parse_command(char *words[], int word_count, struct command *command)
{
    int word_index;
    int argument_count = 0;
    char *filename;

    // clear the settings for the new command
    command->input_file = NULL;

    command->output_file = NULL;

    command->background = 0;

    // check for & at the end
    if (strcmp(words[word_count - 1], "&") == 0)
    {
        command->background = 1;


        word_count--;
    }

    for (word_index = 0; word_index < word_count; word_index++)
    {
        // any remaining & is in the wrong place
        if (strcmp(words[word_index], "&") == 0)
        {
            fprintf(stderr, "& must be at the end\n");

            return -1;
        }

        if (strcmp(words[word_index], "<") == 0 ||

            strcmp(words[word_index], ">") == 0)
        {
            // the operator needs another word after it
            if (word_index + 1 >= word_count)
            {
                fprintf(stderr, "missing filename after %s\n",
                        words[word_index]);
                return -1;
            }

            // another operator is not a filename
            if (is_operator(words[word_index + 1]))

            {
                fprintf(stderr, "missing filename after %s\n",
                        words[word_index]);
                return -1;
            }

            filename = words[word_index + 1];

            if (strcmp(words[word_index], "<") == 0)
            {
                if (command->input_file != NULL)
                    
                {
                    fprintf(stderr, "only one input file is allowed\n");
                    return -1;
                }

                command->input_file = filename;
            }
            else
            {
                if (command->output_file != NULL)
                {
                    fprintf(stderr, "only one output file is allowed\n");
                    return -1;
                }

                command->output_file = filename;
            }

            // skip the filename so it is not passed to the program
            word_index++;
        }
        else
        {
            // ordinary words become program arguments
            command->args[argument_count] = words[word_index];
            argument_count++;
        }
    }

    // execvp needs null at the end of the arguments
    command->args[argument_count] = NULL;

    if (argument_count == 0)
    {
        fprintf(stderr, "missing program name\n");
        return -1;
    }

    return 0;
}


// connect the file to standard input or standard output
int connect_file(int file_descriptor, int standard_descriptor)
{
    // nothing to change if the descriptor already matches
    if (file_descriptor == standard_descriptor)
    {
        return 0;
    }

    // free the stdin or stdout descriptor number
    if (close(standard_descriptor) == -1)
    {
        perror("close");
        close(file_descriptor);
        return -1;
    }

    // dup uses the lowest available descriptor number
    if (dup(file_descriptor) == -1)
    {
        perror("dup");
        close(file_descriptor);
        return -1;
    }

    // the extra descriptor is no longer needed
    if (close(file_descriptor) == -1)
    {
        perror("close");
        return -1;
    }

    return 0;
}


// change input and output in the child only
int redirect_files(const struct command *command)
{
    int file_descriptor;

    if (command->input_file != NULL)
    {
        // the input file must already exist
        file_descriptor = open(command->input_file, O_RDONLY);

        if (file_descriptor == -1)
        {
            perror(command->input_file);
            return -1;
        }

        // read from the file instead of the terminal
        if (connect_file(file_descriptor, STDIN_FILENO) == -1)
        {
            return -1;
        }
    }

    if (command->output_file != NULL)
    {
        // create the file or erase its old contents
        // 0666 allows reading and writing, limited by umask
        file_descriptor = open(command->output_file,
                               O_WRONLY | O_CREAT | O_TRUNC, 0666);

        if (file_descriptor == -1)
        {
            perror(command->output_file);
            return -1;
        }

        // write to the file instead of the terminal
        if (connect_file(file_descriptor, STDOUT_FILENO) == -1)
        {
            return -1;
        }
    }

    return 0;
}


// create a child to run the command
void run_command(const struct command *command)
{
    pid_t child_pid;
    int child_status;

    child_pid = fork();

    if (child_pid == -1)
    {
        perror("fork");
        return;
    }

    // zero means this is the child
    if (child_pid == 0)
    {
        // set up redirection before starting the program
        if (redirect_files(command) == -1)
        {
            _exit(1);
        }

        execvp(command->args[0], command->args);

        // this only runs if execvp failed
        perror(command->args[0]);

        // stop the child so it does not enter the shell loop
        _exit(1);
    }

    // background commands skip the wait
    if (command->background == 0)
    {
        // wait for this child, not another background child
        while (waitpid(child_pid, &child_status, 0) == -1)
        {
            // retry when a signal interrupts the wait
            if (errno != EINTR)
            {
                perror("waitpid");
                break;
            }
        }
    }
}


// collect finished children so they do not remain zombies
void collect_background(void)
{
    pid_t finished_pid;
    int child_status;

    while (1)
    {
        // check any child without waiting for running ones
        finished_pid = waitpid(-1, &child_status, WNOHANG);

        if (finished_pid > 0)
        {
            // check for another finished child
            continue;
        }

        if (finished_pid == -1 && errno == EINTR)
        {
            continue;
        }

        // ECHILD means there are no children left
        if (finished_pid == -1 && errno != ECHILD)
        {
            perror("waitpid");
        }

        // no more finished children to collect
        break;
    }
}