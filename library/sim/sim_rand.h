/* PC 模擬器專用：讓 rand()/srand() 在 Windows（RAND_MAX 32767）和 Linux 結果一樣，也跟板子一樣是 31 位元。
 * simlib3 編譯時用 -include 放在每個檔案最前面。 */
#ifndef SIM_RAND_H
#define SIM_RAND_H
#include <stdlib.h>
int sim_rand(void);
void sim_srand(unsigned int seed);
#undef RAND_MAX
#define RAND_MAX 0x7fffffff
#define rand sim_rand
#define srand sim_srand
#endif
