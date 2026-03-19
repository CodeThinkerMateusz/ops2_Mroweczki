#define _POSIX_C_SOURCE 200809L

#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

#define ERR(source) \
    (fprintf(stderr, "%s:%d\n", __FILE__, __LINE__), perror(source), kill(0, SIGKILL), exit(EXIT_FAILURE))

#define MAX_GRAPH_NODES 32
#define MAX_PATH_LENGTH (2 * MAX_GRAPH_NODES)

#define FIFO_NAME "/tmp/colony_fifo"

volatile sig_atomic_t running = 1;
int my_read_fd;

typedef struct {
    int pipe_fd[2];
} NodePipe;

typedef struct {
    int id;
    int path[MAX_PATH_LENGTH];
    int path_length;
} Ant;

int set_handler(void (*f)(int), int sig)
{
    struct sigaction act = {0};
    act.sa_handler = f;
    if (sigaction(sig, &act, NULL) == -1)
        return -1;
    return 0;
}

void sigint_handler(int sig) {
    running = 0;
    close(my_read_fd);     // musimyodblokowac blokujacy read 
}

void msleep(int ms)
{
    struct timespec tt;
    tt.tv_sec = ms / 1000;
    tt.tv_nsec = (ms % 1000) * 1000000;
    while (nanosleep(&tt, &tt) == -1)
    {
    }
}

void usage(int argc, char* argv[])
{
    printf("%s graph start dest\n", argv[0]);
    printf("  graph - path to file containing colony graph\n");
    printf("  start - starting node index\n");
    printf("  dest - destination node index\n");
    exit(EXIT_FAILURE);
}

int main(int argc, char* argv[])
{
    if (argc != 4)
        usage(argc, argv);

    int start = atoi(argv[2]);
    int dest = atoi(argv[3]);
    FILE* f = fopen(argv[1], "r");
    if(!f){perror("fopen"); return 1;}

    int V;                  // number  of  verices  
    fscanf(f, "%d", &V);    

    int **neighbors = malloc(V * sizeof(int *));            // tablica tablic  sasiadow 
    int *neighbor_count = malloc(V * sizeof(int));          // tablica  ilosci sasaidaow 

    for (int i = 0; i < V; i++) {
        neighbors[i] = malloc(V * sizeof(int));         // inicalizacja gdyby kazdy byl polaczony 
        neighbor_count[i] = 0;
    }

    int u, v;
    while (fscanf(f, "%d %d", &u, &v) == 2){
        neighbors[u][neighbor_count[u]++] = v;
    }
    fclose(f);

    NodePipe *pipes = malloc(V * sizeof(NodePipe));
    for (int i = 0; i < V; i++)
        pipe(pipes[i].pipe_fd);

    for (int i = 0; i < V; i++) {
        pid_t pid = fork();
        if (pid < 0) { perror("fork"); return 1; }
        if (pid == 0) {
            
            for (int j = 0; j < V; j++)
            {
                if(j==i)close(pipes[j].pipe_fd[1]);         // zamykamy swoj write end
                else{
                    close(pipes[j].pipe_fd[0]);             // zamykamy read  end sasiadow  

                    int if_neighbor = 0;                    // zamykamy write  end jeśli nie jest sąsiadem
                    for (int k = 0; k < neighbor_count[i]; k++)
                        if (neighbors[i][k] == j) if_neighbor = 1;   // 1 if is a neighbor  ;0 if  not  neighbor 

                    if (if_neighbor == 0)     // close write end bcs not neighbor 
                        close(pipes[j].pipe_fd[1]);
                }    
            }
            my_read_fd = pipes[i].pipe_fd[0];               // przypisujemy do globalnej zmiennej read end konkretnego dziecka 
                                                            // zeby  sighandler  wiedzial ktore  dziecko zamknac {close}
            set_handler(sigint_handler, SIGINT);            // set int sig 

            srand(time(NULL) ^ getpid()); 

            while(running){
                Ant ant;
                int red = read(my_read_fd, &ant, sizeof(Ant));
                if (red <= 0) break;  // pipe zamknięty lub błąd (np. po SIGINT)

                ant.path[ant.path_length++] = i;

                if (i == dest) {                            // spradz  czy dotarla  mroweczka 
                    printf("Ant %d: found food\n", ant.id);
                    msleep(100);     
                    continue;
                }
                if (neighbor_count[i] == 0 || ant.path_length >= MAX_PATH_LENGTH) {     // spradzamy czy ma sasiadow  
                                                                                        // albo czy nie  przeszla  za daleko mroweczka  
                    printf("Ant %d: got lost\n", ant.id);
                    msleep(100);
                    continue;
                }
                int next = neighbors[i][rand() % neighbor_count[i]];     // wysylamy losowo 
                write(pipes[next].pipe_fd[1], &ant, sizeof(Ant));
                msleep(100);
            }

            // printf("%d:", i);                                    // only for stage 1 
            // for (int j = 0; j < neighbor_count[i]; j++)
            //     printf(" %d", neighbors[i][j]);
            // printf("\n");
            
            for (int k = 0; k < V; k++) free(neighbors[k]);         // tu czyscimy pamiec  dziecka  
            free(neighbors);
            free(neighbor_count);
            exit(0);
        }
    }
    
    for (int i = 0; i < V; i++) {
        close(pipes[i].pipe_fd[0]);  // close  all read  ends
        if (i != start)
            close(pipes[i].pipe_fd[1]);  // rodzic ma tylko write end tylko do start 
    }      

    int ant_id = 0;
    while(1) {
        Ant ant;                        // rodzic rodzi mroweczki 
        ant.id = ant_id++;                 
        ant.path_length = 0;
        write(pipes[start].pipe_fd[1], &ant, sizeof(Ant));  // write end startu   // ktora  mroweczke  wysylamy // ile bajtów  
        msleep(1000);
    }

    for (int i = 0; i < V; i++)     // czekamy na  procesy 
        wait(NULL);

    for (int i = 0; i < V; i++) free(neighbors[i]);  // czescimy pamiec  rodzica 
    free(neighbors);
    free(neighbor_count);

    exit(EXIT_SUCCESS);
}
