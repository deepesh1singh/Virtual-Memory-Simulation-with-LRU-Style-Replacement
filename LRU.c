/*
DEEPESH SINGH
22CS30020
*/

 #include <stdio.h>
 #include <stdlib.h>
 #include <time.h>
 #include <limits.h>
 
 #define FRAME_COUNT 12288      /* Total number of physical memory frames available */
 #define VIRTUAL_PAGES 2048     /* Number of virtual pages per process */
 #define CRITICAL_PAGES 10      /* Number of pages that should always stay in memory */
 #define MIN_FREE_FRAMES 1000   /* Minimum threshold for free frames before using swapping */
 
 /**
  * Page Table Entry structure
  * - flags_and_frame: Bit 15 (present), Bit 14 (referenced), Bits 0-13 (frame number)
  * - usage_pattern: Stores page access history for LRU-like replacement
  */
 typedef struct {
     unsigned short int flags_and_frame;   /* Frame number and status flags */
     unsigned short int usage_pattern;     /* Page usage history for replacement algorithm */
 } PageTableEntry;
 
 /**
  * Process information structure
  * - Stores page table and memory access statistics for each process
  * - Tracks data array size and search queries
  * - Records statistics on different page replacement attempts
  */
 typedef struct {
     PageTableEntry page_dir[VIRTUAL_PAGES];  /* Page table for this process */
     int total_accesses;                      /* Total memory accesses */
     int total_misses;                        /* Total page faults */
     int total_swaps;                         /* Total page replacements */
     int swap_method_counts[4];               /* Count of different replacement methods used */
     int *data_array_length;                  /* Size of simulated data array */
     int *query_values;                       /* Values to search for */
     int search_count;                        /* Number of searches to perform */
 } ProcessInfo;
 
 /**
  * Free Frame Record structure
  * - Tracks information about free frames for optimization
  * - Remembers which process and page previously used this frame
  */
 typedef struct {
     int frame_id;          /* Physical frame ID */
     int previous_proc;     /* Previous process ID that used this frame, -1 if never used */
     int previous_page;     /* Previous page number that used this frame */
 } FreeFrameRecord;
 
 FILE *output_file;         /* File for summary statistics output */
 FILE *verbose_file;        /* File for detailed logging */
 
 /**
  * Initialize processes with data from input file
  * - Allocates memory for process information
  * - Reads array lengths and query values
  * - Initializes page tables and statistics
  */
 void setup_processes(ProcessInfo *procs, int proc_count, int query_count, FILE *input_file) {
     for (int i = 0; i < proc_count; i++) {
         procs[i].search_count = query_count;
         procs[i].data_array_length = (int *)malloc(sizeof(int));
         procs[i].query_values = (int *)malloc(query_count * sizeof(int));
         
         if (fscanf(input_file, "%d", procs[i].data_array_length) != 1) {
             fprintf(stderr, "Failed to read array length for process %d\n", i);
             exit(1);
         }
         
         for (int j = 0; j < query_count; j++) {
             if (fscanf(input_file, "%d", &procs[i].query_values[j]) != 1) {
                 fprintf(stderr, "Failed to read query value %d for process %d\n", j, i);
                 exit(1);
             }
         }
         
         for (int j = 0; j < VIRTUAL_PAGES; j++) {
             procs[i].page_dir[j].flags_and_frame = 0;
             procs[i].page_dir[j].usage_pattern = 0;
         }
         
         procs[i].total_accesses = 0;
         procs[i].total_misses = 0;
         procs[i].total_swaps = 0;
         for (int j = 0; j < 4; j++) {
             procs[i].swap_method_counts[j] = 0;
         }
     }
 }
 
 /**
  * Free memory allocated for process information
  */
 void cleanup_processes(ProcessInfo *procs, int proc_count) {
     for (int i = 0; i < proc_count; i++) {
         free(procs[i].data_array_length);
         free(procs[i].query_values);
     }
     free(procs);
 }
 
 /**
  * Initialize the free frame list at system startup
  * - Sets all frames as free with no previous usage
  */
 void initialize_free_frames(FreeFrameRecord *frame_list) {
     for (int i = 0; i < FRAME_COUNT; i++) {
         frame_list[i].frame_id = i;
         frame_list[i].previous_proc = -1;
         frame_list[i].previous_page = -1;
     }
 }
 
 /**
  * Allocate a free frame from the frame list
  * - Removes the first frame from the free list
  * - Updates free frame count
  * - Returns the frame ID
  */
 int get_free_frame(FreeFrameRecord *frame_list, int *free_count, int proc_id, int page_num) {
     if (*free_count <= 0) {
         fprintf(stderr, "System out of memory - no free frames\n");
         exit(1);
     }
     
     int first_frame = frame_list[0].frame_id;
     
     for (int i = 0; i < *free_count - 1; i++) {
         frame_list[i] = frame_list[i + 1];
     }
     
     (*free_count)--;
     return first_frame;
 }
 
 /**
  * Return all frames owned by a process to the free frame list
  * - Iterates through all pages of the process
  * - Marks each present page as not present
  * - Adds the frame to the free list with history information
  */
 void return_frames(ProcessInfo *proc, FreeFrameRecord *frame_list, int *free_count, int proc_id) {
     for (int page = 0; page < VIRTUAL_PAGES; page++) {
         if (proc->page_dir[page].flags_and_frame & (1 << 15)) {
             int frame = proc->page_dir[page].flags_and_frame & 0x3FFF;
             
             frame_list[*free_count].frame_id = frame;
             frame_list[*free_count].previous_proc = proc_id;
             frame_list[*free_count].previous_page = page;
             (*free_count)++;
             
             proc->page_dir[page].flags_and_frame &= ~(1 << 15);
         }
     }
 }
 
 /**
  * Select a page to replace using LRU-like algorithm
  * - Finds the page with the lowest usage pattern value
  * - Only considers non-critical pages (index >= CRITICAL_PAGES)
  * - Returns the page number of the victim page
  */
 int select_replacement_candidate(ProcessInfo *proc) {
     unsigned short int lowest_usage = 0xFFFF;
     int candidate = -1;
     
     for (int page = CRITICAL_PAGES; page < VIRTUAL_PAGES; page++) {
         if ((proc->page_dir[page].flags_and_frame & (1 << 15)) && 
             (proc->page_dir[page].usage_pattern < lowest_usage)) {
             lowest_usage = proc->page_dir[page].usage_pattern;
             candidate = page;
         }
     }
     
     return candidate;
 }
 
 /**
  * Handle page fault (memory miss)
  * - Allocates a free frame if available
  * - Otherwise, selects a victim page for replacement
  * - Uses optimization to find the best frame:
  *   1. Try to find the page's previous frame
  *   2. Try to find an unused frame
  *   3. Try to find a frame from the same process
  *   4. Use a random frame as last resort
  * - Returns the method used (0-3)
  */
 int handle_memory_miss(ProcessInfo *proc, FreeFrameRecord *frame_list, int *free_count, int proc_id, int page_num) {
     proc->total_misses++;
     
     if (*free_count > MIN_FREE_FRAMES) {
         int frame = get_free_frame(frame_list, free_count, proc_id, page_num);
         proc->page_dir[page_num].flags_and_frame = (1 << 15) | (1 << 14) | frame;
         proc->page_dir[page_num].usage_pattern = 0xFFFF;
         
         fprintf(verbose_file, "    Fault on Page %4d: Free frame %d found\n", page_num, frame);
         
         return 0;
     }
     
     proc->total_swaps++;
     
     int victim_page = select_replacement_candidate(proc);
     if (victim_page == -1) {
         fprintf(stderr, "No suitable page found for replacement in process %d\n", proc_id);
         exit(1);
     }
     
     int victim_frame = proc->page_dir[victim_page].flags_and_frame & 0x3FFF;
     
     fprintf(verbose_file, "    Fault on Page %4d: To replace Page %d at Frame %d [history = %d]\n", 
            page_num, victim_page, victim_frame, proc->page_dir[victim_page].usage_pattern);
     
     /* Method 1: Try to find the page's previous frame */
     for (int i = 0; i < *free_count; i++) {
         if (frame_list[i].previous_proc == proc_id && frame_list[i].previous_page == page_num) {
             int frame = frame_list[i].frame_id;
             
             for (int j = i; j < *free_count - 1; j++) {
                 frame_list[j] = frame_list[j + 1];
             }
             (*free_count)--;
             
             proc->page_dir[page_num].flags_and_frame = (1 << 15) | (1 << 14) | frame;
             proc->page_dir[page_num].usage_pattern = 0xFFFF;
             
             proc->page_dir[victim_page].flags_and_frame &= ~(1 << 15);
             
             frame_list[*free_count].frame_id = victim_frame;
             frame_list[*free_count].previous_proc = proc_id;
             frame_list[*free_count].previous_page = victim_page;
             (*free_count)++;
             
             proc->swap_method_counts[0]++;
             
             fprintf(verbose_file, "        Attempt 1: Page found in free frame %d\n", frame);
             
             return 1;
         }
     }
     
     /* Method 2: Try to find an unused frame */
     for (int i = 0; i < *free_count; i++) {
         if (frame_list[i].previous_proc == -1) {
             int frame = frame_list[i].frame_id;
             
             for (int j = i; j < *free_count - 1; j++) {
                 frame_list[j] = frame_list[j + 1];
             }
             (*free_count)--;
             
             proc->page_dir[page_num].flags_and_frame = (1 << 15) | (1 << 14) | frame;
             proc->page_dir[page_num].usage_pattern = 0xFFFF;
             
             proc->page_dir[victim_page].flags_and_frame &= ~(1 << 15);
             
             frame_list[*free_count].frame_id = victim_frame;
             frame_list[*free_count].previous_proc = proc_id;
             frame_list[*free_count].previous_page = victim_page;
             (*free_count)++;
             
             proc->swap_method_counts[1]++;
             
             fprintf(verbose_file, "        Attempt 2: Unused frame %d found\n", frame);
             
             return 2;
         }
     }
     
     /* Method 3: Try to find a frame from the same process */
     for (int i = 0; i < *free_count; i++) {
         if (frame_list[i].previous_proc == proc_id) {
             int frame = frame_list[i].frame_id;
             int prev_page = frame_list[i].previous_page;
             
             for (int j = i; j < *free_count - 1; j++) {
                 frame_list[j] = frame_list[j + 1];
             }
             (*free_count)--;
             
             proc->page_dir[page_num].flags_and_frame = (1 << 15) | (1 << 14) | frame;
             proc->page_dir[page_num].usage_pattern = 0xFFFF;
             
             proc->page_dir[victim_page].flags_and_frame &= ~(1 << 15);
             
             frame_list[*free_count].frame_id = victim_frame;
             frame_list[*free_count].previous_proc = proc_id;
             frame_list[*free_count].previous_page = victim_page;
             (*free_count)++;
             
             proc->swap_method_counts[2]++;
             
             fprintf(verbose_file, "        Attempt 3: Own page %d found in free frame %d\n", prev_page, frame);
             
             return 3;
         }
     }
     
     /* Method 4: Use a random frame as last resort */
     if (*free_count > 0) {
         int random_index = rand() % *free_count;
         int frame = frame_list[random_index].frame_id;
         
         for (int j = random_index; j < *free_count - 1; j++) {
             frame_list[j] = frame_list[j + 1];
         }
         (*free_count)--;
         
         proc->page_dir[page_num].flags_and_frame = (1 << 15) | (1 << 14) | frame;
         proc->page_dir[page_num].usage_pattern = 0xFFFF;
         
         proc->page_dir[victim_page].flags_and_frame &= ~(1 << 15);
         
         frame_list[*free_count].frame_id = victim_frame;
         frame_list[*free_count].previous_proc = proc_id;
         frame_list[*free_count].previous_page = victim_page;
         (*free_count)++;
         
         proc->swap_method_counts[3]++;
         
         fprintf(verbose_file, "        Attempt 4: Random frame %d selected\n", frame);
         
         return 4;
     }
     
     fprintf(stderr, "Memory allocation failed for process %d, page %d\n", proc_id, page_num);
     exit(1);
 }
 
 /**
  * Simulates a binary search operation on data
  * - Tracks memory accesses and page faults
  * - Simulates data being stored in virtual memory pages
  * - Handles page faults when they occur
  * - Returns the index where target was found, or -1 if not found
  */
 int perform_binary_search(ProcessInfo *proc, FreeFrameRecord *frame_list, int *free_count, int proc_id, int target) {
     int array_size = *(proc->data_array_length);
     int start = 0, end = array_size - 1;
     
     while (start <= end) {
         int middle = (start + end) / 2;
         
         /* Calculate which page contains this array element */
         int page = CRITICAL_PAGES + middle / (4096 / sizeof(int));
         
         proc->total_accesses++;
         
         /* Check if page is in memory, handle fault if not */
         if (!(proc->page_dir[page].flags_and_frame & (1 << 15))) {
             handle_memory_miss(proc, frame_list, free_count, proc_id, page);
         }
         
         /* Mark the page as referenced */
         proc->page_dir[page].flags_and_frame |= (1 << 14);
         
         /* The actual search is simulated - we don't have real data */
         int simulated_value = middle;
         
         if (simulated_value == target) {
             return middle;
         }
         
         if (simulated_value < target) {
             start = middle + 1;
         } else {
             end = middle - 1;
         }
     }
     
     return -1;
 }
 
 /**
  * Updates the usage history for all pages
  * - Shifts usage pattern bits right by one position
  * - Adds the reference bit as the most significant bit
  * - Critical pages are always marked as heavily used
  */
 void update_usage_history(ProcessInfo *proc) {
     for (int page = 0; page < VIRTUAL_PAGES; page++) {
         if (proc->page_dir[page].flags_and_frame & (1 << 15)) {
             int ref = (proc->page_dir[page].flags_and_frame >> 14) & 1;
             
             /* Shift pattern right and add reference bit at MSB */
             proc->page_dir[page].usage_pattern = (proc->page_dir[page].usage_pattern >> 1) | (ref << 15);
             
             /* Clear reference bit */
             proc->page_dir[page].flags_and_frame &= ~(1 << 14);
             
             /* Critical pages are always heavily used */
             if (page < CRITICAL_PAGES) {
                 proc->page_dir[page].usage_pattern = 0xFFFF;
             }
         }
     }
 }
 
 /**
  * Displays memory access statistics for all processes
  * - Shows total accesses, faults, and replacements
  * - Shows breakdown of replacement methods used
  * - Displays percentages for each metric
  * - Provides totals across all processes
  */
 void display_memory_stats(ProcessInfo *procs, int proc_count) {
     int combined_accesses = 0, combined_misses = 0, combined_swaps = 0;
     int combined_methods[4] = {0, 0, 0, 0};
     
     fprintf(output_file, "+++ Page access summary\n");
     fprintf(output_file, "PID     Accesses        Faults         Replacements                        Attempts\n");
     
     for (int i = 0; i < proc_count; i++) {
         ProcessInfo *proc = &procs[i];
         
         fprintf(output_file, "%-3d      %6d    %5d (%6.2f%%)  %5d (%6.2f%%)   %3d + %3d + %3d + %3d  (%5.2f%% + %5.2f%% + %5.2f%% + %5.2f%%)\n",
                i,
                proc->total_accesses,
                proc->total_misses,
                (proc->total_misses * 100.0) / proc->total_accesses,
                proc->total_swaps,
                (proc->total_swaps * 100.0) / proc->total_accesses,
                proc->swap_method_counts[0],
                proc->swap_method_counts[1],
                proc->swap_method_counts[2],
                proc->swap_method_counts[3],
                (proc->total_swaps > 0) ? (proc->swap_method_counts[0] * 100.0) / proc->total_swaps : 0.0,
                (proc->total_swaps > 0) ? (proc->swap_method_counts[1] * 100.0) / proc->total_swaps : 0.0,
                (proc->total_swaps > 0) ? (proc->swap_method_counts[2] * 100.0) / proc->total_swaps : 0.0,
                (proc->total_swaps > 0) ? (proc->swap_method_counts[3] * 100.0) / proc->total_swaps : 0.0);
         
         combined_accesses += proc->total_accesses;
         combined_misses += proc->total_misses;
         combined_swaps += proc->total_swaps;
         for (int j = 0; j < 4; j++) {
             combined_methods[j] += proc->swap_method_counts[j];
         }
     }
     
     fprintf(output_file, "Total    %6d    %5d (%6.2f%%)  %5d (%6.2f%%)   %3d + %3d + %3d + %3d  (%5.2f%% + %5.2f%% + %5.2f%% + %5.2f%%)\n",
            combined_accesses,
            combined_misses,
            (combined_misses * 100.0) / combined_accesses,
            combined_swaps,
            (combined_swaps * 100.0) / combined_accesses,
            combined_methods[0],
            combined_methods[1],
            combined_methods[2],
            combined_methods[3],
            (combined_swaps > 0) ? (combined_methods[0] * 100.0) / combined_swaps : 0.0,
            (combined_swaps > 0) ? (combined_methods[1] * 100.0) / combined_swaps : 0.0,
            (combined_swaps > 0) ? (combined_methods[2] * 100.0) / combined_swaps : 0.0,
            (combined_swaps > 0) ? (combined_methods[3] * 100.0) / combined_swaps : 0.0);
 }
 
 /**
  * Main program function
  * - Initializes files and data structures
  * - Sets up processes and memory management
  * - Runs the simulation for each query in each process
  * - Collects and displays statistics
  */
 int main() {
     srand(time(NULL));
     
     output_file = fopen("output.txt", "w");
     if (!output_file) {
         perror("Cannot create output.txt");
         return 1;
     }
     
     verbose_file = fopen("verboseoutput.txt", "w");
     if (!verbose_file) {
         perror("Cannot create verboseoutput.txt");
         fclose(output_file);
         return 1;
     }
     
     FILE *input = fopen("search.txt", "r");
     if (!input) {
         perror("Cannot open search.txt");
         fclose(output_file);
         fclose(verbose_file);
         return 1;
     }
 
     /* Read process count and query count */
     int proc_count, query_count;
     if (fscanf(input, "%d %d", &proc_count, &query_count) != 2) {
         fprintf(stderr, "Failed to read process count and query count\n");
         fclose(input);
         fclose(output_file);
         fclose(verbose_file);
         return 1;
     }
 
     /* Allocate and initialize process information */
     ProcessInfo *procs = (ProcessInfo *)malloc(proc_count * sizeof(ProcessInfo));
     if (!procs) {
         perror("Failed to allocate memory for processes");
         fclose(input);
         fclose(output_file);
         fclose(verbose_file);
         return 1;
     }
     setup_processes(procs, proc_count, query_count, input);
     fclose(input);
 
     /* Set up physical memory frame management */
     FreeFrameRecord *frame_list = (FreeFrameRecord *)malloc(FRAME_COUNT * sizeof(FreeFrameRecord));
     if (!frame_list) {
         perror("Failed to allocate memory for frame list");
         cleanup_processes(procs, proc_count);
         fclose(output_file);
         fclose(verbose_file);
         return 1;
     }
     initialize_free_frames(frame_list);
     int free_frame_count = FRAME_COUNT;
 
     /* Allocate frames for critical pages */
     for (int i = 0; i < proc_count; i++) {
         for (int j = 0; j < CRITICAL_PAGES; j++) {
             int frame = get_free_frame(frame_list, &free_frame_count, i, j);
             procs[i].page_dir[j].flags_and_frame = (1 << 15) | frame;
             procs[i].page_dir[j].usage_pattern = 0xFFFF;
         }
     }
 
     /* Run simulation: perform binary searches for each process */
     for (int query = 0; query < query_count; query++) {
         for (int pid = 0; pid < proc_count; pid++) {
             if (query < procs[pid].search_count) {
                 fprintf(verbose_file, "+++ Process %d: Search %d\n", pid, query + 1);
                 
                 int target = procs[pid].query_values[query];
                 perform_binary_search(&procs[pid], frame_list, &free_frame_count, pid, target);
                 update_usage_history(&procs[pid]);
             }
         }
     }
 
     /* Clean up: return all frames to free list */
     for (int i = 0; i < proc_count; i++) {
         return_frames(&procs[i], frame_list, &free_frame_count, i);
     }
 
     /* Display final statistics */
     display_memory_stats(procs, proc_count);
 
     /* Clean up resources */
     free(frame_list);
     cleanup_processes(procs, proc_count);
     
     fclose(output_file);
     fclose(verbose_file);
     
     printf("Results have been written to output.txt and verboseoutput.txt\n");
     
     return 0;
 }