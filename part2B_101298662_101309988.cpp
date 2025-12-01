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
#include <sys/sem.h>
#include <sys/wait.h>

#define MAX_RUBRIC_SIZE 5
#define MAX_LINE_LENGTH 8 // for safety
#define MAX_QUESTIONS 5
#define TERMINATOR 9999

#ifndef SHM_MODE
#define SHM_MODE 0600 
#endif

#ifndef SEM_MODE
#define SEM_MODE 0600 
#endif

using namespace std;

typedef struct {
    char rubric[MAX_RUBRIC_SIZE][MAX_LINE_LENGTH];
    int current_student;
    int current_exam;
    int questions_marked[MAX_QUESTIONS];
} SharedData;

union semun {
    int val;
    struct semid_ds *buf;
    unsigned short *array;
};

int sem_rubric, sem_question, sem_exam;

void sem_wait(int semID) {
    struct sembuf P;
    P.sem_num = 0;
    P.sem_op = -1;
    P.sem_flg = 0;
    if (semop(semID, &P, 1) < 0) {
        perror("sem_wait(): error wait semop()");
        exit(1);
    }
}

void sem_signal(int semID) {
    struct sembuf V;
    V.sem_num = 0;
    V.sem_op = +1;
    V.sem_flg = 0;
    if (semop(semID, &V, 1) < 0) {
        perror("sem_signal(): error signal semop()");
        exit(1);
    }
}

/**
 * assume file always named "rubric.txt" and will always have
 * the intial rubric at the beginning of execution.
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
 * assume folder always naed "student-files/" and will always have
 * the files named "studentX.txt" where X repr exam number starting
 * from 1 and X++
 * 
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
    // change to wehre when all quetsion done one ta can load 
    cout << "[load_exam() TA1] loaded student: " << line << endl; 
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
 * if change rubric
 * only one TA writes at a time - implement in part b
 * 
 * used sem_rubric for critical section
 * 
 * @param shm pointer to the shared data
 * @param TA_id number ID for TA that is currently reviewing the rubric
 */
void TA_review_rubric(SharedData *shm, int TA_id) {
    for (int i=0; i<MAX_QUESTIONS; i++) {
        usleep((500 + rand() % 501) * 1000);
        cout << "[TA_review_rubric() TA" << TA_id << "] reviewing: " << shm->rubric[i] << endl;

        if (rand() % 4 == 0) {
            // critical section: updating rubric at excersie i
            sem_wait(sem_rubric);
            cout << "[TA_review_rubric() TA" << TA_id << "] LOCKED" << endl;

            char *comma = strchr(shm->rubric[i], ',');
            if (comma && comma[1] != '\0') {
                comma[1] = comma[1] + 1;
                save_rubric(shm);
                cout << "TA_review_rubric() TA" << TA_id << "] updated: " << shm->rubric[i] << endl;
            }
            
            sem_signal(sem_rubric);
            cout << "[TA_review_rubric() TA" << TA_id << "] UNLOCKED" << endl;
        }
      
    }
}

/**
 * use sem_question so only one TA marks a question at a time
 * 
 * @param shm pointer to the shared data
 * @param TA_id number ID for TA that is currently marking the exam
 */
void TA_mark_exam(SharedData *shm, int TA_id) {
    while(1) {
        sem_wait(sem_question);
        cout << "[TA_mark_exam() TA" << TA_id << "] LOCKED" << endl;
        cout << "[TA_mark_exam() TA" << TA_id << "] check if all questions marked for student " << shm->current_student << endl;
        int question = -1;
        for(int i=0; i<MAX_QUESTIONS; i++) {
            if (shm->questions_marked[i] == 0) {
                shm->questions_marked[i] = 1;
                question = i;
                cout << "[TA_mark_exam() TA" << TA_id << "] " << question+1 << " not marked" << endl;
                break;
            }
        }
        sem_signal(sem_question);
        cout << "[TA_mark_exam() TA" << TA_id << "] UNLOCKED" << endl;

        if (question == -1) {
            cout << "[TA_mark_exam() TA" << TA_id << "] all questions marked: exiting" << endl;
            return;
        }

        usleep((1000 + rand() % 1001) * 1000);
        cout << "[TA_mark_exam() TA" << TA_id << "] marking question: " << question+1 << " for student number: " << shm->current_student << endl;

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
   
    srand(time(NULL));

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

    // semaphores
    sem_rubric = semget(IPC_PRIVATE, 1, SEM_MODE);
    sem_question = semget(IPC_PRIVATE, 1, SEM_MODE);
    sem_exam = semget(IPC_PRIVATE, 1, SEM_MODE);

    if (sem_rubric < 0 || 
        sem_question < 0 || 
        sem_exam < 0) 
        {
        perror("error main(): failed semget()");
        exit(1);
    }

    union semun arg;
    arg.val = 1;
    if (semctl(sem_rubric, 0, SETVAL, arg) < 0 || 
        semctl(sem_question, 0, SETVAL, arg) < 0 || 
        semctl(sem_exam, 0, SETVAL, arg) < 0) 
        {
        perror("error main(): semctl SETVAL");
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
                
                /*
                 * if all questions marked, only one TA loads next exam
                 * assume TA1 loads
                 * sem_exam used so only one TA advances current_exam
                 */
                sem_wait(sem_question);
                bool all_qMarked = true;
                for (int i=0; i<MAX_QUESTIONS; i++) {
                    if (shm->questions_marked[i] == 0) {
                        all_qMarked = false;
                        break;
                    }
                }
                sem_signal(sem_question);
                
                if(all_qMarked) {
                    sem_wait(sem_exam);
                    if (TA_id == 1 && shm->current_student != TERMINATOR) {
                        shm->current_exam++;
                        load_exam(shm);
                    }
                    sem_signal(sem_exam);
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
        perror("error main(): semctl cant IPC_RMID shared");
        exit(1);
    }
    if (semctl(sem_rubric, 0, IPC_RMID, arg) < 0 || 
        semctl(sem_question, 0, IPC_RMID, arg) < 0 || 
        semctl(sem_exam, 0, IPC_RMID, arg) < 0) 
        {
        perror("error main(): semctl cant IPC_RMID sem");
        exit(1);
    }

    return 0;
}