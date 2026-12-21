#ifndef SHELL_H

#define SHELL_H

// space for one command line
#define INPUT_SIZE 1500

// include a spot for the ending null pointer
#define MAX_ARGS 80


// store the command details
struct command
{
    char *args[MAX_ARGS];

    char *input_file;

    char *output_file;

    int background;
};

// read a command line
int read_command(char line[]);

// split the line into word
int split_command(char line[], char *words[]);

// check for < >, or &
int is_operator(const char *word);

// get the arguments and command settings
int parse_command(char *words[], int word_count, struct command *command);

// connect a file to stdin or stdout
int connect_file(int file_descriptor, int standard_descriptor);

// open the files needed for redirection
int redirect_files(const struct command *command);

// run the program in a child
void run_command(const struct command *command);

// clean up finished background children
void collect_background(void);


#endif