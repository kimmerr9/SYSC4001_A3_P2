#include <iostream>
#include <fstream>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <unistd.h>
#include <sys/types.h>
#include <sys/ipc.h>
#include <sys/shm.h>
#include <sys/wait.h>

#define MAX_RUBRIC_SIZE 5
#define MAX_LINE_LENGTH 8 // for safety
#define MAX_QUESTIONS 5
#define TERMINATOR 9999

#ifndef SHM_MODE
#define SHM_MODE 0600 
#endif

using namespace std;

typedef struct {
    char rubric[MAX_RUBRIC_SIZE][MAX_LINE_LENGTH];
    int current_student;
    int current_exam;
    int questions_marked[MAX_QUESTIONS];
} SharedData;

/**
 * startup 
 * load rubric: one copy for all
 * load first exam file
 * 
 * @param shm pointer to the shared data
 */
void load_rubric(SharedData *shm) {
    ifstream file("rubric.txt");
    if (!file) {
        perror("error load_rubric(): could not load rubric file");
        exit(1);
    }

    string line;
    for (int i=0; i<MAX_QUESTIONS; i++) {
        getline(file, line);
        snprintf(shm->rubric[i], sizeof(shm->rubric[i]), "%s", line.c_str());
    }
}

/**
 * @param shm pointer to the shared data
 */
void load_exam(SharedData *shm) {
    string path = "student-files/student" + to_string(shm->current_exam) + ".txt";

    ifstream folder(path);
    if (!folder) {
        perror("error load_exam(): could not load student exam folder");
        exit(1);
    }

    string line;
    getline(folder, line);
    shm->current_student = stoi(line); // converts to int, line keeps the leading zeros

    for (int i = 0; i < MAX_QUESTIONS; i++) {
        shm->questions_marked[i] = 0;
    }
    // one of the TAs should load the next exam file into shared memory. assume for part2a TA1 does this.
    cout << "[load_exam() TA1] Loaded student: " << line << endl; 
}

/**
 * @param shm pointer to the shared data
 */
void save_rubric(SharedData* shm) {
    ofstream save("rubric.txt");
    if (!save) {
        perror("save_rubric(): could not open rubric file");
        exit(1);
    }

    for (int i = 0; i < MAX_RUBRIC_SIZE; i++) {
        save << shm->rubric[i] << endl;
    }
}


/**
 * before TA marks each exam
 * review fives lines of rubric to determine if it needs to be corrected 
 * 0.5-1s
 * use random number generated plus delay, not just a hardcoded one
 * 
 * if change rubric
 * letter replace with next letter in ASCII "C+1"
 * saves
 * only one TA writes at a time - implement in part b
 * 
 * @param shm pointer to the shared data
 * @param TA_id number ID for TA that is currently reviewing the rubric
 */
void TA_review_rubric(SharedData *shm, int TA_id) {
    for (int i=0; i<MAX_QUESTIONS; i++) {
        usleep((500 + rand() % 501) * 1000);
        cout << "[TA_review_rubric() TA" << TA_id << "] reviewing: " << shm->rubric[i] << endl;

        if (rand() % 4 == 0) {
            char *comma = strchr(shm->rubric[i], ',');
            if (comma && comma[1] != '\0') {
                comma[1] = comma[1] + 1;
                save_rubric(shm);
                cout << "TA_review_rubric() TA" << TA_id << "] updated: " << shm->rubric[i] << endl;
            }
        }
      
    }
}

/**
 * when marking a question
 * selects question that hasnt been marked and not currently being marked
 * 1-2s per question
 * print student number and exercise number 
 * try to mark another
 * 
 * once all questions are done being marked
 * load next exam file into mem
 * 
 * @param shm pointer to the shared data
 * @param TA_id number ID for TA that is currently marking the exam
 */
void TA_mark_exam(SharedData *shm, int TA_id) {
    for (int i=0; i<MAX_QUESTIONS; i++) {
        if (shm->questions_marked[i] == 0) {
            shm->questions_marked[i] = 1;

            usleep((1000 + rand() % 1001) * 1000);
            cout << "[TA_mark_exam() TA" << TA_id << "] marking question: " << i+1 << " for student number: " << shm->current_student << endl;
        }
    }
}

int main(int argc, char *argv[]) {
    if (argc < 2) {;
        cerr << "missing arguments main(): syntax: $./file <numTAs>" << endl;
        exit(1);
    }

    int numTAs = stoi(string(argv[1]));
    if(numTAs < 2) {
        cerr << "missing arguments main(): need at least 2 TAs" << endl;
        exit(1);
    }

    int shmID = shmget(IPC_PRIVATE, sizeof(SharedData), SHM_MODE);
    if (shmID < 0) {
        perror( "error main(): failed shmget()");
        exit(1);
    }

    SharedData *shm = (SharedData*) shmat(shmID, NULL, 0);
    if ((long)shm < 0) {
        perror("error main(): failed shmat()");
        exit(1);
    }
    load_rubric(shm);
    shm->current_exam = 1;
    load_exam(shm);
    
    // TA process
    for (int i=0; i<numTAs; i++) {
        pid_t pid = fork();

        if (pid < 0) {
            perror("error main(): fork failed");
            exit(1);
        }

        if (pid == 0) {
            int TA_id = i+1;
            srand(time(NULL) ^ (getpid() << 16));

            while(1) {
                if (shm->current_student == TERMINATOR) {
                    cout << "[main() TA" << TA_id << "] TERMINATOR: exiting" << endl;
                    exit(0);
                }

                TA_review_rubric(shm, TA_id);
                TA_mark_exam(shm, TA_id);

                if (TA_id == 1) {
                    shm->current_exam++;
                    load_exam(shm);
                }

                usleep(200000);
            }

        }
    }

    for (int i=0; i<numTAs; i++) {
        wait(NULL);
    }

    if (shmdt(shm) < 0) {
        perror("error main(): failed shmdt()");
        exit(1);
    }
    if (shmctl(shmID, IPC_RMID, NULL) < 0) {
        perror("error main(): cant IPC_RMID shared");
        exit(1);
    }

    return 0;
}