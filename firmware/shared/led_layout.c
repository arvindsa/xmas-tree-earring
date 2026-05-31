/**
 * led_layout.c -- Christmas-tree ear-ring LED geometry
 * ====================================================
 * Defines the led_positions[] table.  See led_layout.h for full docs.
 *
 * Raw (x, y) from pcb/christmas-tree-ear-ring-bottom-pos.csv (mm):
 *
 *   Chain  Ref    Group   x        y
 *   -----  -----  ------  -------  ------
 *     0    D1     tree3   128.585  134.75
 *     1    D2     tree3   117.485  135.55
 *     2    D4     tree3   146.115  138.80
 *     3    D5     tree3   145.885  127.35
 *     4    D6     tree3   124.900  124.10
 *     5    D8     tree2   129.685  110.75
 *     6    D9     tree2   145.315  114.15
 *     7    D7     tree2   140.785  106.75
 *     8    D10    tree1   137.985   94.65
 *     9    D12    tree1   128.115   99.15
 *    10    D13    star    138.900   73.40
 *    11    D11    star    128.585   75.85
 *
 * Normalisation:
 *   X_MIN = 117.485  X_MAX = 146.115  X_RANGE = 28.630
 *   Y_MIN =  73.400  Y_MAX = 138.800  Y_RANGE = 65.400
 *
 *   xn = round( (x - X_MIN) / X_RANGE * 255 )
 *   yn = round( (1 - (y - Y_MIN) / Y_RANGE) * 255 )   <- inverted: 0=bottom
 */

#include "led_layout.h"

const led_pos_t led_positions[NUM_LEDS] =
{
    /*  idx  ref    xn   yn   group            */
    {   99,  16, LED_GROUP_TREE3 },  /*  0  D1  */
    {    0,  13, LED_GROUP_TREE3 },  /*  1  D2  */
    {  255,   0, LED_GROUP_TREE3 },  /*  2  D4  */
    {  253,  45, LED_GROUP_TREE3 },  /*  3  D5  */
    {   66,  57, LED_GROUP_TREE3 },  /*  4  D6  */
    {  109, 109, LED_GROUP_TREE2 },  /*  5  D8  */
    {  248,  96, LED_GROUP_TREE2 },  /*  6  D9  */
    {  208, 125, LED_GROUP_TREE2 },  /*  7  D7  */
    {  183, 172, LED_GROUP_TREE1 },  /*  8  D10 */
    {   95, 155, LED_GROUP_TREE1 },  /*  9  D12 */
    {  191, 255, LED_GROUP_STAR  },  /* 10  D13 */
    {   99, 245, LED_GROUP_STAR  },  /* 11  D11 */
};
