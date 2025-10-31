/**
 * @file server.c
 * @brief Multi-threaded Object Store Server Implementation
 *
 * This server provides persistent storage for binary objects using Unix domain sockets.
 * It handles concurrent client connections using a thread pool architecture and stores
 * objects in the filesystem with per-client namespacing.
 *
 * Architecture:
 * - Main thread: Accepts incoming connections
 * - Signal handler thread: Processes SIGUSR1 (stats) and shutdown signals
 * - Worker threads: Handle client requests (REGISTER, STORE, RETRIEVE, DELETE, LEAVE)
 *
 * @author Gennaro Baratta
 * @date 2018/19
 */

#define _POSIX_C_SOURCE 200809L
#include <assert.h>
#include <communication.h>
#include <fcntl.h>
#include <pthread.h>
#include <request.h>
#include <signal.h>
#include <stdio.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/time.h>
#include <sys/types.h>
#include <time.h>

/* Command hash values for switch statement (computed from command strings) */
#define REGISTER -1825436278  /**< Hash value for "REGISTER" command */
#define STORE 235691186       /**< Hash value for "STORE" command */
#define RETRIVE 1392069094    /**< Hash value for "RETRIEVE" command */
#define DELETE -1417066568    /**< Hash value for "DELETE" command */
#define LEAVE 226835570       /**< Hash value for "LEAVE" command */

#define NUM_THREADS 12        /**< Maximum number of worker threads in the pool */
#define MAX_WAIT_TIME_IN_SECONDS (4)  /**< Timeout for waiting on worker threads */

/* Global variables */
int listenfd;  /**< Listening socket file descriptor */

/* Signal handling */
static volatile sig_atomic_t stopFlag = 0;  /**< Flag for graceful shutdown (set by signal handler) */
pthread_mutex_t worker_stop_mtx = PTHREAD_MUTEX_INITIALIZER;  /**< Mutex protecting stopFlag */

/* Worker thread management */
volatile int worker_num = 1;  /**< Current number of active worker threads (including signal thread) */
pthread_mutex_t worker_num_mtx = PTHREAD_MUTEX_INITIALIZER;  /**< Mutex protecting worker_num */
pthread_cond_t worker_num_cond = PTHREAD_COND_INITIALIZER;  /**< Condition variable for worker availability */

/**
 * @brief Wait for worker threads to become available
 *
 * Blocks until the number of active workers drops below the specified threshold.
 * Uses a timed wait to prevent indefinite blocking.
 *
 * @param numworker Maximum number of workers to wait for
 * @return 0 on success, non-zero on timeout or error
 */
static int waitForWorkers(int numworker) {
  int ret = 0;
  struct timespec ts;
  clock_gettime(CLOCK_REALTIME, &ts);
  ts.tv_sec += MAX_WAIT_TIME_IN_SECONDS;
  pthread_mutex_lock(&worker_num_mtx);
  while (worker_num >= numworker && ret == 0) {
    ret = pthread_cond_timedwait(&worker_num_cond, &worker_num_mtx, &ts);
  }
  if (ret != 0) {
    if (errno == ETIMEDOUT)
      perror("Abnormal starvation of threads. Aborting server...");
    else if (errno == EINVAL)
      perror("Waiting for avaiable threads");
    fflush(stderr);
  }
  pthread_mutex_unlock(&worker_num_mtx);
  return 0;
}

/**
 * @brief Signal handler thread function
 *
 * Dedicated thread that waits for signals and processes them:
 * - SIGUSR1: Prints server statistics (connected clients, objects, storage size)
 * - SIGINT/SIGQUIT/SIGTSTP: Initiates graceful shutdown
 *
 * @param arg Pointer to sigset_t containing signals to handle
 * @return NULL on exit
 */
static void* sig_thread(void* arg) {
  sigset_t* set = arg;
  int s, sig;
  while (1) {
    s = sigwait(set, &sig);
    if (s != 0) {
      perror("sigwait");
    }
    switch (sig) {
      case SIGUSR1:
        printf("Print statistics...\n");
        handle_print_stats();
        break;
      default:
        pthread_mutex_lock(&worker_stop_mtx);
        stopFlag = 1;
        pthread_mutex_unlock(&worker_stop_mtx);
        // pthread_mutex_lock(&worker_num_mtx);
        s = waitForWorkers(2);
        // pthread_mutex_unlock(&worker_num_mtx);

        SYSCALL(s, shutdown(listenfd, SHUT_RD), "Error shutdowning");

        pthread_mutex_lock(&worker_num_mtx);
        worker_num--;
        pthread_mutex_unlock(&worker_num_mtx);
        return (NULL);
    }
  }
}

/**
 * @brief Hash function for command parsing
 *
 * Computes a hash value from a command string using the djb2 algorithm.
 * This allows using a switch statement for command dispatch instead of strcmp chains.
 *
 * @param cmd Command string to hash (e.g., "REGISTER", "STORE", etc.)
 * @return Hash value of the command
 */
int parseCmd(const char* cmd) {
  assert(cmd != NULL);

  int hash = 5381;
  int c;

  while ((c = *cmd++))
    hash = ((hash << 5) + hash) + c;

  // printf(":%d \n", hash);
  return hash;
}

/**
 * @brief Worker thread function for handling client connections
 *
 * Each client connection gets its own thread that processes requests in a loop:
 * - REGISTER: Register client with unique name
 * - STORE: Store binary object with specified name and length
 * - RETRIEVE: Retrieve previously stored object
 * - DELETE: Delete stored object
 * - LEAVE: Disconnect client gracefully
 *
 * Thread exits when client disconnects or stopFlag is set.
 *
 * @param arg Client socket file descriptor (cast to long)
 * @return NULL on exit
 */
void* clientHandler(void* arg) {
  int unused;
  long fd = (long)arg;

  // tokenizzazione
  char* token;
  char *tokFull, *tokHeader;
  char* cmd;

  int ret;
  char* response = NULL;
  char buf[BUFSIZE];

  char header[BUFSIZE];
  int leave = 0;

  void* block = NULL;

  char name[BUFSIZE];
  char nameFile[BUFSIZE];

  char* pathFile;

  char* res = NULL;

  size_t sizeForRetrive = 0;
  do {
    pthread_mutex_lock(&worker_stop_mtx);
    if (stopFlag) {
      pthread_mutex_unlock(&worker_stop_mtx);
      break;
    }
    pthread_mutex_unlock(&worker_stop_mtx);
    CHECKNULL(response, calloc(BUFSIZE, sizeof(char)),
              "Error on calloc memory");

    memset(buf, 0, BUFSIZE);
    SYSCALL(ret, read(fd, buf, BUFSIZE), "first read ");
    if (ret < 1) {
      handle_disconnect(name);
      break;
    }
    CHECKNULL(token, strtok_r(buf, "\n", &tokFull), "Error tokening header");
    sprintf(header, "%s", token);

    CHECKNULL(cmd, strtok_r(token, " ", &tokHeader), "Error tokening command");
    switch (parseCmd(cmd)) {
      case REGISTER:

        CHECKNULL(token, strtok_r(NULL, " ", &tokHeader), "tokName");
        sprintf(name, "%s", token);
        ret = handle_register(name);
        if (ret == 0) {
          sprintf(response, "OK \n");
        } else {
          sprintf(response, "KO not registred\n");
        }
        break;
      case STORE:
        // può essere NULL
        block = strtok_r(NULL, "", &tokFull);

        CHECKNULL(token, strtok_r(NULL, " ", &tokHeader), "tokName");
        sprintf(nameFile, "%s", token);
        char* lenStr;
        CHECKNULL(lenStr, strtok_r(NULL, " ", &tokHeader), "tokLen");
        size_t len;
        len = strtol(lenStr, NULL, 10);
        if (errno == EINVAL || errno == ERANGE) {
          strcpy(response, "KO error on data length\n");
          break;
        }
        CHECKNULL(pathFile,
                  calloc(strlen("data/") + strlen(name) + strlen(nameFile) + 2,
                         sizeof(char)),
                  "Error on calloc pathFile");

        sprintf(pathFile, "data/%s/%s", name, nameFile);
        // potential len, i cannot use strlen on void*
        size_t maxLenBlock = BUFSIZE - 1 - strlen(header);  // 2=\n-1 in first
                                                            // read
        // insted of read the rest of data and concatenate in a new block, i'll
        // read the rest of potential data in handle_store, concatenating
        // directly on the file. A little problem of separation of concerns
        ret = handle_store(pathFile, block, len, maxLenBlock, fd);
        if (ret == 0) {
          strcpy(response, "OK \n");
        } else {
          strcpy(response, "KO \n");
        }
        free(pathFile);
        break;
      case RETRIVE:

        CHECKNULL(token, strtok_r(NULL, " ", &tokHeader), "tokName");
        sprintf(nameFile, "%s", token);

        CHECKNULL(pathFile,
                  calloc(strlen("data/") + strlen(name) + strlen(nameFile) + 2,
                         sizeof(char)),
                  "Error on calloc pathFile");

        sprintf(pathFile, "data/%s/%s", name, nameFile);

        ret = handle_retrive(pathFile, &res);
        if (ret > 0) {
          sizeForRetrive = ret;
          response = res;
        } else {
          sprintf(response, "KO \n");
        }

        free(pathFile);
        break;
      case DELETE:
        CHECKNULL(token, strtok_r(NULL, " ", &tokHeader), "tokName");
        sprintf(nameFile, "%s", token);
        CHECKNULL(pathFile,
                  calloc(strlen("data/") + strlen(name) + strlen(nameFile) + 2,
                         sizeof(char)),
                  "Error on calloc pathFile");

        sprintf(pathFile, "data/%s/%s", name, nameFile);

        ret = handle_delete(pathFile);
        if (ret == 0) {
          sprintf(response, "OK \n");
        } else {
          sprintf(response, "KO \n");
        }

        free(pathFile);
        break;
      case LEAVE:
        if (handle_disconnect(name) == 0) {
          sprintf(response, "OK \n");
        } else {
          sprintf(response, "KO removing user for connected users\n");
        }
        leave = 1;
        break;
      default:
        printf("Error! header [%s] is not correct\n", header);
    }
    if (sizeForRetrive == 0) {
      SYSCALL(ret, writen(fd, response, strlen(response)), "write");
    } else {
      SYSCALL(ret, writen(fd, response, sizeForRetrive), "write");
      sizeForRetrive = 0;
    }

    free(response);
  } while (leave != 1);

  pthread_mutex_lock(&worker_num_mtx);
  worker_num--;
  pthread_mutex_unlock(&worker_num_mtx);
  pthread_cond_signal(&worker_num_cond);
  SYSCALL(unused, close(fd), "Error on close");
  return (NULL);
}

/**
 * @brief Set file descriptor to non-blocking mode
 *
 * @param fd File descriptor to modify
 * @return 0 on success, -1 on error
 */
int setNoBlocking(int fd) {
  int unused;
  int flags;
  SYSCALL(flags, fcntl(fd, F_GETFL), "fcntl");
  flags |= O_NONBLOCK;
  SYSCALL(unused, fcntl(fd, F_SETFL, flags), "fcntl");
  return unused;
}

/**
 * @brief Cleanup function called at program exit
 *
 * Removes the Unix socket file and frees the hash table.
 * Registered via atexit() to ensure cleanup even on abnormal termination.
 */
void cleanup() {
  int unused;
  if ((unused = unlink(SOCKNAME)) == -1) {
    if (errno == ENOENT)
      return;
    perror("unlink");
  }
  freeTable();
}
/**
 * @brief Main server entry point
 *
 * Initializes the server components:
 * 1. Creates Unix domain socket at SOCKNAME (objstore.sock)
 * 2. Creates data/ directory for object storage
 * 3. Blocks signals and creates signal handler thread
 * 4. Enters accept loop to handle client connections
 * 5. Spawns worker threads for each client (up to NUM_THREADS)
 * 6. Waits for graceful shutdown signal
 *
 * @return EXIT_SUCCESS on normal termination, errno value on error
 */
int main() {
  int unused;
  pthread_t tid[NUM_THREADS];
  pthread_attr_t attr;

  ISZERO(unused, pthread_attr_init(&attr), "Error init pthread_attr");

  pthread_attr_setdetachstate(&attr, PTHREAD_CREATE_DETACHED);

  initTable();
  if ((unused = unlink(SOCKNAME)) == -1) {
    if (!(errno == ENOENT)) {
      perror("unlink");
      return -1;
    }
  }
  ISZERO(unused, atexit(cleanup), "Atexit");
  SYSCALL(listenfd, socket(AF_UNIX, SOCK_STREAM, 0), "socket");

  struct sockaddr_un serv_addr;
  memset(&serv_addr, '0', sizeof(serv_addr));
  serv_addr.sun_family = AF_UNIX;
  strncpy(serv_addr.sun_path, SOCKNAME, strlen(SOCKNAME) + 1);

  int enable = 1;
  if (setsockopt(listenfd, SOL_SOCKET, SO_REUSEADDR, &enable, sizeof(enable)) ==
      -1) {
    perror("setsockopt()");
    exit(errno);
  }

  SYSCALL(unused,
          bind(listenfd, (struct sockaddr*)&serv_addr, sizeof(serv_addr)),
          "bind");
  SYSCALL(unused, listen(listenfd, MAXBACKLOG), "listen");

  if (mkdir("data", 0777) && errno != EEXIST) {
    printf("error while trying to create data directory\n");
    exit(errno);
  }

  sigset_t set;

  // block signal
  SYSCALL(unused, sigemptyset(&set), "Error on sigemptyset");
  SYSCALL(unused, sigaddset(&set, SIGINT), "Error on sigaddset");
  SYSCALL(unused, sigaddset(&set, SIGQUIT), "Error on sigaddset");
  SYSCALL(unused, sigaddset(&set, SIGUSR1), "Error on sigaddset");
  SYSCALL(unused, sigaddset(&set, SIGTSTP), "Error on sigaddset");
  ISZERO(unused, pthread_sigmask(SIG_BLOCK, &set, NULL), "pthread_sigmask");
  ISZERO(unused, pthread_create(&tid[0], &attr, &sig_thread, (void*)&set),
         "pthread_create");
  long connfd;

  pthread_mutex_lock(&worker_stop_mtx);
  while (stopFlag == 0) {
    pthread_mutex_unlock(&worker_stop_mtx);
    if ((connfd = accept(listenfd, (struct sockaddr*)NULL, NULL)) == -1) {
      if (!(errno == EAGAIN || errno == EWOULDBLOCK)) {
        if (errno == EINVAL) {
          printf("Listen socket isn't listening, closing server...\n");
          break;
        }
        perror("accept");
      }
    } else {
      unused = waitForWorkers(NUM_THREADS);
      if (unused != 0) {
        printf("cazz");
        break;
      }
      // timer on block receiving from client
      struct timeval tv;
      tv.tv_sec = 2;
      tv.tv_usec = 0;
      if (setsockopt(connfd, SOL_SOCKET, SO_RCVTIMEO, (struct timeval*)&tv,
                     sizeof(struct timeval))) {
        perror("setsockopt: rcvtimeo");
        exit(1);
      }
      pthread_mutex_lock(&worker_num_mtx);
      pthread_create(&tid[worker_num], &attr, &clientHandler, (void*)connfd);
      worker_num++;
      pthread_mutex_unlock(&worker_num_mtx);
    }

    pthread_mutex_lock(&worker_stop_mtx);
  }
  pthread_attr_destroy(&attr);

  waitForWorkers(1);
  SYSCALL(unused, close(listenfd), "Error on close");
  exit(EXIT_SUCCESS);
}
