/*
 Maryam Al-Naami
 mxa220202
*/
#include <string.h>
#include <stdio.h>     
#include <stdlib.h>   
#include <stdint.h>  
#include <inttypes.h>  
#include <errno.h>     // for EINTR
#include <fcntl.h>     
#include <unistd.h>    
#include <sys/types.h>
#include <sys/stat.h>
#include <sys/mman.h>
#include "common_threads.h"
#include "common.h"

void Usage(char*); // Print out the usage of the program and exit.
void* tree(void *arg);
uint32_t jenkins_one_at_a_time_hash(const uint8_t* , uint64_t );

// block size
#define BSIZE 4096

// thread struct
struct threadAttr {
  uint8_t *arr;   // file
  int threadi;    // thread index number (1st thread, 2nd thread, etc)
  int totalThreads;
  int bPerThread;
  off_t filesize;
};

int 
main(int argc, char** argv) 
{
  int32_t fd;
  uint32_t nblocks;

  // input checking 
  if (argc != 3)
    Usage(argv[0]);

  // open input file
  fd = open(argv[1], O_RDWR);
  if (fd == -1) {
    perror("open failed");
    exit(EXIT_FAILURE);
  }

  int totalThreads = atoi(argv[2]);   // total number of threads from input
  // use fstat to get file size
  // calculate nblocks 
  // use fstat to get file size
  struct stat fileStat;   // struct for holding info about file
  fstat(fd, &fileStat);   // fstat fills in that struct with info on the file using its fd
  off_t fsize = fileStat.st_size;

  nblocks = fsize/BSIZE;  // # of blocks per thread
  printf(" no. of blocks = %u \n", nblocks);
  int bPerThread2 = nblocks/totalThreads;  // number of blocks per threads
  printf("num Threads = %d\n", totalThreads);
  printf("Blocks per Thread = %d\n", bPerThread2);

  /*
    Create root thread: create the thread for the root node, then use recursion to step into the rest of the nodes/threads in tree() 
  */
  void *arr =  mmap(NULL, fsize, PROT_READ, MAP_PRIVATE, fd, 0);

  double start = GetTime();
  struct threadAttr attr;
  attr.arr = arr;
  attr.filesize = fsize;
  attr.threadi = 0;  // start at 0 for root node, will increment later in the tree function
  attr.totalThreads = totalThreads;
  attr.bPerThread = bPerThread2;

  pthread_t root;
  Pthread_create(&root, NULL, tree, &attr);

  void *rootHash;
  Pthread_join(root, &rootHash);

  uint32_t hash = (uint32_t)(uintptr_t)rootHash;   // first makes rootHash an int pointer, then makes it of type uint32_t

  double end = GetTime();
  printf("hash value = %u \n", hash);
  printf("time taken = %f \n", (end - start));
  close(fd);
  return EXIT_SUCCESS;


}

void* tree(void *arg) {
  struct threadAttr *attr = (struct threadAttr*)arg;  // pointer to the same struct passed through pthreads in main

  pthread_t leftThread;
  pthread_t rightThread;

  size_t threadi = attr->threadi;          // index of thread number
  off_t filesize = attr->filesize;
  size_t leftNodei = 2 * (threadi) + 1;    // index of left nodes
  size_t rightNodei = 2 * (threadi) + 2;   // index of right nodes
  uint8_t *arr = attr->arr;             // pointer to file
  size_t totalThreads = attr->totalThreads;   // total number of threads indicated by the user
  size_t bPerThread2 = attr->bPerThread;         // calculation result of number of threads per block
  size_t firstblock = threadi * bPerThread2;    // the first block in the range of blocks assigned for that thread
  size_t lastblock = firstblock + bPerThread2;  // the last block in the range of blocks assigned for that thread
  size_t blockSize = (lastblock - firstblock) * BSIZE;

  // make sure blocksize does not go over/overflow
 if ((firstblock * BSIZE) + blockSize > filesize) {
    blockSize = filesize - (firstblock * BSIZE);
 }

  /*
    Hash: find the hash value of current thread
  */
  uint32_t currentHash = jenkins_one_at_a_time_hash(arr + (firstblock * BSIZE), blockSize);  // hash from beginning of file + offset that depends on the threads index

  if (leftNodei >= totalThreads) { // base case, leaf node so no children exit 
    pthread_exit((void*)(uintptr_t)currentHash);
  }

  /*
    Create threads for left and right trees: recursively creates the left and right trees and their nodes
    Parent waits for child before concatenating hash results
  */

  // left tree
  if (leftNodei < totalThreads){
    struct threadAttr leftChild;
    leftChild = *attr;     // copy attr of parent attr
    leftChild.threadi = leftNodei;  // change only the thread ID
    Pthread_create(&leftThread, NULL, tree, &leftChild);
  } 

  // right tree
  if (rightNodei < totalThreads){
    struct threadAttr rightChild;
    rightChild = *attr;              // copy attr of parent attr
    rightChild.threadi = rightNodei;  // change only the thread ID
    Pthread_create(&rightThread, NULL, tree, &rightChild);
  }

  void *leftChildResult;
  uint32_t leftTreeResult = 0;
  if (leftNodei < totalThreads){
    pthread_join(leftThread, &leftChildResult);
    leftTreeResult = (uint32_t)(uintptr_t)leftChildResult;   // store the result returned by pthread_exit 
  }
  
  void *rightChildResult;
  uint32_t rightTreeResult = 0;
  if (rightNodei < totalThreads){
    pthread_join(rightThread, &rightChildResult);
    rightTreeResult = (uint32_t)(uintptr_t)rightChildResult;
  }

  /*
    Final Hash: find the concatenated hash value of parent + left child + right child
  */

  // arrays to temporarily store and convert the hash values
  char finalCat[1000] = "";
  char currentHashCat[20];
  char leftHashCat[20];
  char rightHashCat[20];
  
  // convert the hash values from int to strings/char arrays
  sprintf(currentHashCat, "%u", currentHash);   
  strcat(finalCat, currentHashCat);  // concatenate the hash of the current node/thread (parent hash) into finalHash

  // only concatenate the right and left hashes if they had a thread created
  if (leftNodei < totalThreads) {
    sprintf(leftHashCat, "%u", leftTreeResult);
    strcat(finalCat, leftHashCat);
  }

  if (rightNodei < totalThreads) {
    sprintf(rightHashCat, "%u", rightTreeResult);
    strcat(finalCat, rightHashCat);
  }

  // hash the combined hash value and return to root in main
  uint32_t result = jenkins_one_at_a_time_hash((uint8_t*)finalCat, strlen(finalCat));
  pthread_exit((void*)(uintptr_t)result);
}

uint32_t 
jenkins_one_at_a_time_hash(const uint8_t* key, uint64_t length) 
{
  uint64_t i = 0;
  uint32_t hash = 0;

  while (i != length) {
    hash += key[i++];
    hash += hash << 10;
    hash ^= hash >> 6;
  }
  hash += hash << 3;
  hash ^= hash >> 11;
  hash += hash << 15;
  return hash;
}


void 
Usage(char* s) 
{
  fprintf(stderr, "Usage: %s filename num_threads \n", s);
  exit(EXIT_FAILURE);
}
