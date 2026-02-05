#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include <string.h>
#include <termios.h>
#include <sys/time.h>
#include <sys/timerfd.h>

/******************************** Definitions *********************************/
#ifndef ARRAY_SIZE
#define ARRAY_SIZE(arr)		(sizeof(arr) / sizeof(arr[0]))
#endif
#ifndef MAX
#define MAX(a, b)			((a) > (b) ? (a) : (b))
#endif

#define CHECK_VALUE_MIN_MAX(v, min, max)	((v) < (min) || (v) > (max))

#define DEBUG 0
#if DEBUG
#define PDEBUG(fmt, ...) fprintf(stderr, "%s %d: "fmt, __func__, __LINE__, ##__VA_ARGS__)
#else
#define PDEBUG(fmt, ...)
#endif

#define COLOR_ASCII_BLACK	"30"
#define COLOR_ASCII_RED		"31"
#define COLOR_ASCII_GREEN	"32"
#define COLOR_ASCII_YELLOW	"33"
#define COLOR_ASCII_BLUE	"34"
#define COLOR_ASCII_PURPLE	"35"
#define COLOR_ASCII_CYAN	"36"
#define COLOR_ASCII_WHITE	"37"

#define CHAR_UNOPENED	'-'
#define CHAR_FLAG		'F'
#define CHAR_MINE		'M'

struct Block {
	unsigned long print_options;
#define PRINT_OPTIONS_DIM		0x01
#define PRINT_OPTIONS_ITALIC	0x02
#define PRINT_OPTIONS_BOLD		0x04
#define PRINT_OPTIONS_HIGHLIGHT	0x08
#define PRINT_OPTIONS_WARN		0x10
	unsigned long block_attributes;
#define BLOCK_ATTRIBUTES_IS_OEPNED	0x01
#define BLOCK_ATTRIBUTES_IS_FLAG	0x02
#define BLOCK_ATTRIBUTES_IS_MINE	0x04
	int n_mines_around;	/* assigned in board_precompute_mines(...), only once after mines are placed */
	char c;
};

#define BLOCK_IS_OPENED(block)	(block->block_attributes & BLOCK_ATTRIBUTES_IS_OEPNED)
#define BLOCK_IS_MINE(block)	(block->block_attributes & BLOCK_ATTRIBUTES_IS_MINE)
#define BLOCK_IS_FLAG(block)	(block->block_attributes & BLOCK_ATTRIBUTES_IS_FLAG)

enum BOARD_STATE {
	BOARD_STATE_FIRST_OPEN,
	BOARD_STATE_NOT_FINISHED,
	BOARD_STATE_FINISHED,
	BOARD_STATE_GAME_OVER,
	BOARD_STATE_USER_QUIT,
};

struct Board {
	int state;
	int n_col;
	int n_row;
	int n_mines;
	int n_flags;
	int n_lives;
	struct timeval tv;
	int cur_x;
	int cur_y;
	struct Block blocks[];
};

enum ACTION {
	ACTION_NONE,
	ACTION_MOVE_UP,
	ACTION_MOVE_DOWN,
	ACTION_MOVE_RIGHT,
	ACTION_MOVE_LEFT,
	ACTION_OPEN,
	ACTION_FLAG,
	ACTION_QUIT,
	ACTION_REFRESH,
};

/**
 * Recurse through A~H where A~H looks like
 *     A,      B, C
 *     D, (x, y), E
 *     F,      G, H
 * and automatically skip NULL case.
 */
#define FOR_BLOCKS_AROUND(board, block, x, y, i, j, exclude_orig) \
	for (i = x - 1; i <= x + 1; i++) \
	{ \
		for (j = y - 1; j <= y + 1; j++) \
		{ \
			block = board_get_block(board, i, j); \
			if (block == NULL) \
				continue; \
			if (exclude_orig && i == x && j == y) \
				continue; \

#define FOR_BLOCKS_AROUND_END \
		} \
	} \

/**
 * Recurse through EVERY block on the board
 * and automatically skip NULL case.
 */
#define FOR_EACH_BLOCK(board, block, i, j) \
	for (i = 0; i < board->n_col; i++) \
	{ \
		for (j = 0; j < board->n_row; j++) \
		{ \
			block = board_get_block(board, i, j); \
			if (block == NULL) \
				continue; \

#define FOR_EACH_BLOCK_END \
		} \
	} 

struct Argument {
	int r;
	int c;
	float rate;
	int n_lives;
#define DEFAULT_N_LIVES	1
#define DEFAULT_ROWS	24
#define DEFAULT_COLUMNS	24
#define DEFAULT_RATE	0.2
#define COLUMN_MIN		12
#define COLUMN_MAX		64
#define ROW_MIN			12
#define ROW_MAX			64
#define RATE_MAX		0.9
#define RATE_MIN		0.1
};

/****************************** Local Functions *******************************/
static void print_help(const char *argv0);
static void parse_arg(int argc, char *argv[], struct Argument *arg);

static void rand_seed_set(int seed);

static int tv_get_seconds_passed(struct timeval *tv);

static void _move_print_cursor(int x, int y);
static void move_print_cursor(int x, int y);
static const char *char_get_color(char c);
static char block_get_char(struct Block *block);
static void _block_print(struct Block *block);
static void block_print(struct Block *block, int x, int y);

static void block_update_print_option_mine(struct Board *b, struct Block *block, int x, int y);
static void block_update_print_option_flag(struct Board *b, struct Block *block, int x, int y);
static void block_update_print_option_opened(struct Board *b, struct Block *block, int x, int y);
static int block_update_print_option(struct Board *b, struct Block *block, int x, int y);

static void board_update_ui_info(struct Board *b);
static void _board_update_ui(struct Board *b, int x, int y, int spread);
static void board_update_ui(struct Board *b, int x, int y, int spread);

static int board_check_flags_around_block(struct Board *b, int x, int y);
static int board_compute_blocks_around_block(struct Board *b, int x, int y);
static int board_compute_unopened_around_block(struct Board *b, int x, int y);
static int board_compute_flags_around_block(struct Board *b, int x, int y);
static int board_compute_mines_around_block(struct Board *b, int x, int y);
static int board_compute_opened_mines_around_block(struct Board *b, int x, int y);

static void board_blink_cursor_hide(struct Board *b);
static void board_flag(struct Board *b, int x, int y);
static int board_check_complete(struct Board *b);
static void board_reveal_every_mine(struct Board *b);
static void board_precompute_mines(struct Board *b);
static void board_place_mines(struct Board *b, int exclude_x, int exclude_y);
static void board_open_unflagged_mines_around(struct Board *b, int x, int y);
static void board_open_mine(struct Board *b, int x, int y);
static void board_open_unopened_block(struct Board *b, int x, int y);
static void board_open_opened_block(struct Board *b, int x, int y);
static void board_open(struct Board *b, int x, int y);
static void board_set_highlight(struct Board *b, int x, int y, int highlight);
static void board_move_cursor(struct Board *b, int action);
static int board_should_quit(struct Board *b);
static void board_print_info(struct Board *b);
static void board_print_board(struct Board *b);
static void board_print(struct Board *b);
static void board_first_print_info(struct Board *b);
static void board_first_print_board(struct Board *b);
static void board_first_print(struct Board *b);
static struct Block *board_get_block(struct Board *b, int x, int y);
static void board_destroy(struct Board *b);
static struct Board *board_create(int n_col, int n_row, int n_mines, int n_lives);

static void process_action(int action, struct Board *b);
static int stdin_buf_to_action(char **buf_ptr, int *buf_remain_len);
static void timer_fd_start(int fd);
static void termios_init(void);
static void termios_reset(void);

/****************************** Local Variables *******************************/
static int timer_fd;
static struct Board *game_board;
static struct termios old_termios;
struct Argument arg = {
	.r = DEFAULT_ROWS,
	.c = DEFAULT_COLUMNS,
	.rate = DEFAULT_RATE,
	.n_lives = DEFAULT_N_LIVES,
};

static void
print_help(const char *argv0)
{
	printf("%s -r <rows> -c <columns> -R <rate> -n <n lives>\n", argv0);
	printf("\t<rows>: Number of rows, default is %d, range %d ~ %d\n", DEFAULT_ROWS, ROW_MIN, ROW_MAX);
	printf("\t<columns>: Number of columns, default is %d, range %d ~ %d\n", DEFAULT_COLUMNS, COLUMN_MIN, COLUMN_MAX);
	printf("\t<rate>: Should be between 0.1 to 0.9, and default is %.2f, range %.2f ~ %.2f\n", DEFAULT_RATE, RATE_MIN, RATE_MAX);
	printf("\t<n_lives>: Number of lives, and default is %d\n", DEFAULT_N_LIVES);
	printf("\t        <number of mine> = <row> * <column> * <rate>\n");
}

static void
parse_arg(int argc, char *argv[], struct Argument *arg)
{
	int c;
	char *endptr;

	while ((c = getopt(argc, argv, "hr:c:R:n:")) != -1)
	{
		switch (c)
		{
			case 'r':
				arg->r = strtol(optarg, &endptr, 0);
				if (*endptr != '\0')
					goto out_help_invalid_arg;
				if (CHECK_VALUE_MIN_MAX(arg->r, ROW_MIN, ROW_MAX))
					goto out_help_invalid_arg;
				break;
			case 'c':
				arg->c = strtol(optarg, &endptr, 0);
				if (*endptr != '\0')
					goto out_help_invalid_arg;
				if (CHECK_VALUE_MIN_MAX(arg->c, COLUMN_MIN, COLUMN_MAX))
					goto out_help_invalid_arg;
				break;
			case 'R':
				arg->rate = strtof(optarg, &endptr);
				if (*endptr != '\0')
					goto out_help_invalid_arg;
				if (CHECK_VALUE_MIN_MAX(arg->rate, RATE_MIN, RATE_MAX))
					goto out_help_invalid_arg;
				break;
			case 'n':
				arg->n_lives = strtol(optarg, &endptr, 0);
				if (*endptr != '\0')
					goto out_help_invalid_arg;
				break;
			case 'h':
			default:
				goto out_help;
		}
	}

	return;

out_help_invalid_arg:
	printf("Invalid argument: %s\n", optarg);
out_help:
	print_help(argv[0]);
	exit(0);
}

static void
rand_seed_set(int seed)
{
	if (seed < 0)
	{
		time_t t;
		time(&t);
		seed = t;
	}

	srand(seed);
}

static int
tv_get_seconds_passed(struct timeval *tv)
{
	struct timeval tv_now;
	int sec;

	gettimeofday(&tv_now, NULL);

	sec = tv_now.tv_sec - tv->tv_sec;

	if (tv_now.tv_usec < tv->tv_usec)
		sec -= 1; /* This prevent second value updated for NOT even 1 second passed */

	return sec;
}

static void
_move_print_cursor(int x, int y)
{
	printf("\033[%d;%dH", y, x);
}

static void
move_print_cursor(int x, int y)
{
	/* call _move_print_cursor(...) with border & info field offset */
	_move_print_cursor((x + 1) * 2 + 2, y + 6);
}

static const char *
char_get_color(char c)
{
	switch (c)
	{
		case CHAR_MINE:
		case '8':
			return COLOR_ASCII_RED;
		case '7':
			return COLOR_ASCII_PURPLE;
		case '6':
		case '5':
			return COLOR_ASCII_BLUE;
		case '4':
		case '3':
			return COLOR_ASCII_CYAN;
		case '2':
		case '1':
			return COLOR_ASCII_GREEN;
		default:
			break;
	}
	return COLOR_ASCII_WHITE;
}

static char
block_get_char(struct Block *block)
{
	/* dicide what character should be printed */
	if (BLOCK_IS_OPENED(block))
	{
		if (BLOCK_IS_MINE(block))
			return CHAR_MINE;
		else
			return block->n_mines_around == 0 ? ' ' : '0' + block->n_mines_around;
	}

	if (BLOCK_IS_FLAG(block))
		return CHAR_FLAG;

#if DEBUG
	if (BLOCK_IS_MINE(block))
		return CHAR_MINE;
#endif

	return CHAR_UNOPENED;
}

static void
_block_print(struct Block *block)
{
	const char *color;

	block->c = block_get_char(block);
	color = char_get_color(block->c);

	PDEBUG("character: %c, print_options: %04lX, attributes: 0%04lX\n",block->c, block->print_options, block->block_attributes);
	/* start print escape code */
	printf(block->print_options & PRINT_OPTIONS_HIGHLIGHT ? "\033[7" : "\033[0");
	if (block->print_options & PRINT_OPTIONS_BOLD)
		printf(";1");

	if (block->print_options & PRINT_OPTIONS_DIM)
		printf(";2");

	if (block->print_options & PRINT_OPTIONS_ITALIC)
		printf(";3");

	if (block->print_options & PRINT_OPTIONS_WARN)
		printf(";"COLOR_ASCII_RED);
	else
	{
		if (color != NULL)
			printf(";%s", color);
	}
	putchar('m');	/* finish print escape code */

	putchar(block->c);

	/* reset those escape code */
	printf("\033[0m");
}

static void
block_print(struct Block *block, int x, int y)
{
	move_print_cursor(x, y);
	_block_print(block);
}

static void
block_update_print_option_mine(struct Board *b, struct Block *block, int x, int y)
{
	block->print_options = PRINT_OPTIONS_BOLD;
}

static void
block_update_print_option_flag(struct Board *b, struct Block *block, int x, int y)
{
	int i;
	int j;
	struct Block *_block;
	int not_secured = 0;

	FOR_BLOCKS_AROUND(b, _block, x, y, i, j, 1)
	{
		int n_flags;
		int n_unopened;

		if (BLOCK_IS_MINE(_block))
			continue;

		if (!BLOCK_IS_OPENED(_block))
		{
			not_secured = 1;
			goto for_loop_break;
		}
		n_flags = board_compute_flags_around_block(b, i, j);
		n_unopened = board_compute_unopened_around_block(b, i, j);

		if (n_flags != _block->n_mines_around ||
			n_flags != n_unopened)
		{
			not_secured = 1;
			goto for_loop_break;
		}
	}
	FOR_BLOCKS_AROUND_END

for_loop_break:
	if (!not_secured)
		block->print_options |= PRINT_OPTIONS_DIM;
}

static void
block_update_print_option_opened(struct Board *b, struct Block *block, int x, int y)
{
	int n_flags;
	int n_opened_mines;
	int n_unopened;

	n_flags = board_compute_flags_around_block(b, x, y);
	n_unopened = board_compute_unopened_around_block(b, x, y);
	n_opened_mines = board_compute_opened_mines_around_block(b, x, y);

	if (block->n_mines_around == n_flags + n_opened_mines)
	{
		if (n_unopened == n_flags)
			block->print_options |= PRINT_OPTIONS_DIM;
		else
			block->print_options |= PRINT_OPTIONS_BOLD;
	}
	else if (block->n_mines_around < n_flags + n_opened_mines)
		block->print_options |= PRINT_OPTIONS_BOLD | PRINT_OPTIONS_WARN;
}

static int
block_update_print_option(struct Board *b, struct Block *block, int x, int y)
{
	unsigned long old_print_options;

	old_print_options = block->print_options;

	block->print_options = 0;
	if (x == b->cur_x && y == b->cur_y)
		block->print_options |= PRINT_OPTIONS_HIGHLIGHT;

	if (BLOCK_IS_OPENED(block))
	{
		block_update_print_option_opened(b, block, x, y);
	}
	else
	{
		if (BLOCK_IS_FLAG(block))
		{
			block_update_print_option_flag(b, block, x, y);
		}
		else
		{
			;
		}
	}

	/* return 1 if display character c is different or print_options changed */
	if (old_print_options != block->print_options ||
		block->c != block_get_char(block))
		return 1;

	return 0;
}

static void
board_update_ui_info(struct Board *b)
{
	/* see board_first_print_info(...) to find cursor X & Y */

	if (b->state != BOARD_STATE_FIRST_OPEN)
	{
		_move_print_cursor(24 ,1);
		printf("%d", tv_get_seconds_passed(&b->tv));
	}

	_move_print_cursor(9 ,3);
	printf("%d      ", b->n_flags);
	_move_print_cursor(9 ,4);
	printf("%d      ", b->n_lives);
}

static void
_board_update_ui(struct Board *b, int x, int y, int spread)
{
	int i;
	int j;
	struct Block *block;

	block = board_get_block(b, x, y);
	if (block == NULL)
		return;

	if (!block_update_print_option(b, block, x, y))
		return;	/* no update, return */

	block_print(block, x, y);
	
	/* trying to update the neighbors of that block(x, y) */
	FOR_BLOCKS_AROUND(b, block, x, y, i, j, 1)
	{
		_board_update_ui(b, i, j, 1);
	}
	FOR_BLOCKS_AROUND_END

}

static void
board_update_ui(struct Board *b, int x, int y, int spread)
{
	struct Block *block;

	block = board_get_block(b, x, y);
	if (block == NULL)
		return;

	block_update_print_option(b, block, x, y);
	block_print(block, x, y);

	if (spread)
	{
		int i;
		int j;

		FOR_BLOCKS_AROUND(b, block, x, y, i, j, 1)
		{
			_board_update_ui(b, i, j, 1);
		}
		FOR_BLOCKS_AROUND_END
	}
}

static int
board_check_flags_around_block(struct Board *b, int x, int y)
{
	int i;
	int j;
	struct Block *block;
	int n;

	n = 0;
	FOR_BLOCKS_AROUND(b, block, x, y, i, j, 1)
	{
		if (BLOCK_IS_MINE(block))
			continue;

		if (BLOCK_IS_FLAG(block))
		{
			/* placed flag on wrong block */
			n++;
		}
	}
	FOR_BLOCKS_AROUND_END

	return n;
}

static int __attribute__((unused))
board_compute_blocks_around_block(struct Board *b, int x, int y)
{
	int i;
	int j;
	struct Block *block;
	int n;

	n = 0;
	FOR_BLOCKS_AROUND(b, block, x, y, i, j, 1)
	{
		n++;
	}
	FOR_BLOCKS_AROUND_END

	return n;
}

static int
board_compute_unopened_around_block(struct Board *b, int x, int y)
{
	int i;
	int j;
	struct Block *block;
	int n;

	n = 0;
	FOR_BLOCKS_AROUND(b, block, x, y, i, j, 1)
	{
		if (BLOCK_IS_OPENED(block))
			continue;
		n++;
	}
	FOR_BLOCKS_AROUND_END

	return n;
}

static int
board_compute_flags_around_block(struct Board *b, int x, int y)
{
	int i;
	int j;
	struct Block *block;
	int n;

	n = 0;
	FOR_BLOCKS_AROUND(b, block, x, y, i, j, 1)
	{
		if (!BLOCK_IS_FLAG(block))
			continue;
		n++;
	}
	FOR_BLOCKS_AROUND_END

	return n;
}

static int
board_compute_mines_around_block(struct Board *b, int x, int y)
{
	int i;
	int j;
	struct Block *block;
	int n;

	n = 0;
	FOR_BLOCKS_AROUND(b, block, x, y, i, j, 1)
	{
		if (!BLOCK_IS_MINE(block))
			continue;
		n++;
	}
	FOR_BLOCKS_AROUND_END

	return n;
}

static int
board_compute_opened_mines_around_block(struct Board *b, int x, int y)
{
	int i;
	int j;
	struct Block *block;
	int n;

	n = 0;
	FOR_BLOCKS_AROUND(b, block, x, y, i, j, 1)
	{
		if (BLOCK_IS_MINE(block) &&
			BLOCK_IS_OPENED(block))
		{
			n++;
		}
	}
	FOR_BLOCKS_AROUND_END

	return n;
}

static void
board_blink_cursor_hide(struct Board *b)
{
	_move_print_cursor(2, b->n_row + 7);
}

static void
board_flag(struct Board *b, int x, int y)
{
	struct Block *block;
	block = board_get_block(b, x, y);

	if (BLOCK_IS_OPENED(block))
		return;

	if (BLOCK_IS_FLAG(block))
	{
		block->block_attributes &= ~BLOCK_ATTRIBUTES_IS_FLAG;
		b->n_flags--;
	}
	else
	{
		block->block_attributes |= BLOCK_ATTRIBUTES_IS_FLAG;
		b->n_flags++;
	}

	board_update_ui(b, x, y, 1);
	board_update_ui_info(b);
}

static int
board_check_complete(struct Board *b)
{
	int i;
	int j;
	struct Block *block;

	FOR_EACH_BLOCK(b, block, i, j)
	{
		if (!BLOCK_IS_MINE(block) &&
			!BLOCK_IS_OPENED(block))
		{
			PDEBUG("block at (%d, %d) is not opened.\n", i, j);
			return 0;	/* there are still non-mine blocks not opened */
		}
	}
	FOR_EACH_BLOCK_END

	return 1;
}

static void
board_reveal_every_mine(struct Board *b)
{
	int i;
	int j;
	struct Block *block;

	FOR_EACH_BLOCK(b, block, i, j)
	{
		if (!BLOCK_IS_MINE(block))
			continue;

		/* after attribute is set,
		 * block_update_print_option_mine(...) and block_print(...) prints mine.
		 */
		block->block_attributes |= BLOCK_ATTRIBUTES_IS_OEPNED;
		block_update_print_option_mine(b, block, i, j);
		block_print(block, i, j);
	}
	FOR_EACH_BLOCK_END
}

static void
board_precompute_mines(struct Board *b)
{
	int i;
	int j;

	/* only called once on first_open */

	for (i = 0; i < b->n_col; i++)
	{
		for (j = 0; j < b->n_row; j++)
		{
			struct Block *block;

			block = board_get_block(b, i, j);
			if (block == NULL)
				continue;

			if (BLOCK_IS_MINE(block))
				continue;

			block->n_mines_around = board_compute_mines_around_block(b, i, j);
		}
	}
}

static void
board_place_mines(struct Board *b, int exclude_x, int exclude_y)
{
	int n_mine_placed;
	int x;
	int y;

	/* only called once on first_open */

	n_mine_placed = 0;
	while(n_mine_placed < b->n_mines)
	{
		struct Block *block;

		x = rand() % b->n_col;
		y = rand() % b->n_row;

		if (x == exclude_x && y == exclude_y)
			continue;

		block = board_get_block(b, x, y);
		if (block == NULL)
			continue;
		if (BLOCK_IS_MINE(block))
			continue;
		block->block_attributes |= BLOCK_ATTRIBUTES_IS_MINE;

		n_mine_placed++;
	}
}

static void
board_open_unflagged_mines_around(struct Board *b, int x, int y)
{
	int i;
	int j;
	struct Block *block;

	FOR_BLOCKS_AROUND(b, block, x, y, i, j, 1)
	{
		if (!BLOCK_IS_MINE(block))
			continue;

		if (BLOCK_IS_FLAG(block))
			continue;

		block->block_attributes |= BLOCK_ATTRIBUTES_IS_OEPNED;
	}
	FOR_BLOCKS_AROUND_END

}

static void
board_open_mine(struct Board *b, int x, int y)
{
	struct Block *block;

	block = board_get_block(b, x, y);
	if (block == NULL)
		return;

	block->block_attributes |= BLOCK_ATTRIBUTES_IS_OEPNED;
}

static void
board_open_unopened_block(struct Board *b, int x, int y)
{
	struct Block *block;

	block = board_get_block(b, x, y);
	if (block == NULL)
		return;

	if (BLOCK_IS_OPENED(block))
		return;

	if (BLOCK_IS_MINE(block))
		return;

	block->block_attributes |= BLOCK_ATTRIBUTES_IS_OEPNED;
	if (BLOCK_IS_FLAG(block))
	{
		block->block_attributes &= ~BLOCK_ATTRIBUTES_IS_FLAG;
		b->n_flags--;
	}

	if (block->n_mines_around == 0)
	{
		int i;
		int j;

		FOR_BLOCKS_AROUND(b, block, x, y, i, j, 1)
		{
			board_open_unopened_block(b, i, j);
		}
		FOR_BLOCKS_AROUND_END
	}
}


static void
board_open_opened_block(struct Board *b, int x, int y)
{
	int i;
	int j;
	struct Block *block;

	FOR_BLOCKS_AROUND(b, block, x, y, i, j, 1)
	{
		if (BLOCK_IS_OPENED(block))
			continue;

		board_open_unopened_block(b, i, j);
	}
	FOR_BLOCKS_AROUND_END
}

static void
board_open(struct Board *b, int x, int y)
{
	struct Block *block;

	block = board_get_block(b, x, y);
	if (block == NULL)
		return;

	if (BLOCK_IS_FLAG(block))
		return;

	if (b->state == BOARD_STATE_FIRST_OPEN)
	{
		PDEBUG("first open.\n");

		b->state = BOARD_STATE_NOT_FINISHED;

		gettimeofday(&b->tv, NULL);
		timer_fd_start(timer_fd);

		board_place_mines(b, x, y);
		board_precompute_mines(b);
		board_open(b, x, y);
		return;
	}

	if (BLOCK_IS_OPENED(block))
	{
		int n_miss;

		if (BLOCK_IS_MINE(block) ||
			block->n_mines_around != board_compute_flags_around_block(b, x, y) + board_compute_opened_mines_around_block(b, x, y))
			return;

		/* check if flags around that block are all in places of mines */
		n_miss = board_check_flags_around_block(b, x, y);
		if (n_miss != 0)
		{
			b->n_lives -= n_miss;
			if (b->n_lives <= 0)
			{
				board_reveal_every_mine(b);
				b->state = BOARD_STATE_GAME_OVER;
				return;
			}
			board_open_unflagged_mines_around(b, x, y);
		}
		else
			board_open_opened_block(b, x, y);
	}
	else
	{
		if (BLOCK_IS_MINE(block))
		{
			b->n_lives--;
			if (b->n_lives <= 0)
			{
				board_reveal_every_mine(b);
				b->state = BOARD_STATE_GAME_OVER;
				return;
			}
			board_open_mine(b, x, y);
		}
		else
			board_open_unopened_block(b, x, y);
	}

	/* by now, all the blocks to be opened should be already recursively opened. */

	board_update_ui(b, x, y, 1);
	board_update_ui_info(b);
	if (board_check_complete(b))
	{
		PDEBUG("Finished.\n");
		b->state = BOARD_STATE_FINISHED;
		board_reveal_every_mine(b);
	}
}

static void
board_set_highlight(struct Board *b, int x, int y, int highlight)
{
	struct Block *block;
	block = board_get_block(b, x, y);

	if (block == NULL)
		return;

	if (highlight)
		block->print_options |= PRINT_OPTIONS_HIGHLIGHT;
	else
		block->print_options &= ~PRINT_OPTIONS_HIGHLIGHT;

	block_print(block, x, y);
}

static void
board_move_cursor(struct Board *b, int action)
{
	board_set_highlight(b, b->cur_x, b->cur_y, 0);

	switch (action)
	{
		case ACTION_MOVE_UP:
			if (b->cur_y <= 0)
				break;
			b->cur_y--;
			break;
		case ACTION_MOVE_DOWN:
			if (b->cur_y >= b->n_row - 1)
				break;
			b->cur_y++;
			break;
		case ACTION_MOVE_RIGHT:
			if (b->cur_x >= b->n_col - 1)
				break;
			b->cur_x++;
			break;
		case ACTION_MOVE_LEFT:
			if (b->cur_x <= 0)
				break;
			b->cur_x--;
			break;
		default:
			break;
	}

	board_set_highlight(b, b->cur_x, b->cur_y, 1);
}

static int
board_should_quit(struct Board *b)
{
	switch (b->state)
	{
		case BOARD_STATE_GAME_OVER:
		case BOARD_STATE_FINISHED:
		case BOARD_STATE_USER_QUIT:
			return 1;
		default:
			break;
	}

	return 0;
}

static void
board_print_info(struct Board *b)
{
	int sec_passed;

	sec_passed = b->state == BOARD_STATE_FIRST_OPEN ? 0 : tv_get_seconds_passed(&b->tv);

	printf(" Time passed(seconds): %d\n", sec_passed);

	printf(" Mines: %d\n", b->n_mines);
	printf(" Flags: %d\n", b->n_flags);
}

static void
board_print_board(struct Board *b)
{
	int i;
	int j;
	struct Block *block;

	/* upper border */
	putchar(' ');
	putchar('+');
	for (i = 0; i < b->n_col; i++)
	{
		putchar('-');
		putchar('-');
	}
	putchar('-');
	putchar('+');
	putchar('\n');

	for (i = 0; i < b->n_row; i++)
	{
		/* left border */
		putchar(' ');
		putchar('|');

		for (j = 0; j < b->n_col; j++)
		{
			block = board_get_block(b, j, i);
			if (block == NULL)
				continue;
			putchar(' ');
			_block_print(block);
		}

		/* right border and newline */
		putchar(' ');
		putchar('|');
		putchar('\n');
	}

	/* lower border */
	putchar(' ');
	putchar('+');
	for (i = 0; i < b->n_col; i++)
	{
		putchar('-');
		putchar('-');
	}
	putchar('-');
	putchar('+');
	putchar('\n');

}

static void
board_print(struct Board *b)
{
	board_print_info(b);
	board_print_board(b);
}

static void
board_first_print_info(struct Board *b)
{
	printf(" Time passed(seconds): 0\n");
	printf(" Mines: %d\n", b->n_mines);
	printf(" Flags: 0\n");
	printf(" Lives: %d\n", b->n_lives);
}

static void
board_first_print_board(struct Board *b)
{
	int i;
	int j;

	/* upper border */
	putchar(' ');
	putchar('+');
	for (i = 0; i < b->n_col; i++)
	{
		putchar('-');
		putchar('-');
	}
	putchar('-');
	putchar('+');
	putchar('\n');

	for (i = 0; i < b->n_row; i++)
	{
		/* left border */
		putchar(' ');
		putchar('|');

		for (j = 0; j < b->n_col; j++)
		{
			putchar(' ');
			if (i == 0 && j == 0)
				printf("\033[7m%c\033[0m", CHAR_UNOPENED);
			else
				putchar(CHAR_UNOPENED);
		}

		/* right border and newline */
		putchar(' ');
		putchar('|');
		putchar('\n');
	}

	/* lower border */
	putchar(' ');
	putchar('+');
	for (i = 0; i < b->n_col; i++)
	{
		putchar('-');
		putchar('-');
	}
	putchar('-');
	putchar('+');
	putchar('\n');
}

static void
board_first_print(struct Board *b)
{
	board_first_print_info(b);
	board_first_print_board(b);
}

static struct Block *
board_get_block(struct Board *b, int x, int y)
{
	int index;

	if (x >= b->n_col ||
		x < 0 ||
		y >= b->n_row ||
		y < 0)
		return NULL;

	index = x + y * b->n_col;

	return &b->blocks[index];
}

static void
board_destroy(struct Board *b)
{
	free(b);
}

static struct Board *
board_create(int n_col, int n_row, int n_mines, int n_lives)
{
	int size;
	struct Board *b;

	size = sizeof(struct Board);
	size += n_col * n_row * sizeof(struct Block);
	b = malloc(size);
	memset(b, 0, size);

	b->n_col = n_col;
	b->n_row = n_row;
	b->n_mines = n_mines;
	b->n_lives = n_lives;

	return b;
}

static void
process_action(int action, struct Board *b)
{
	PDEBUG("action: %d\n", action);
	switch (action)
	{
		case ACTION_OPEN:
			board_open(b, b->cur_x, b->cur_y);
			break;
		case ACTION_FLAG:
			board_flag(b, b->cur_x, b->cur_y);
			break;
		case ACTION_QUIT:
			b->state = BOARD_STATE_USER_QUIT;
			break;
		case ACTION_MOVE_UP:
		case ACTION_MOVE_DOWN:
		case ACTION_MOVE_RIGHT:
		case ACTION_MOVE_LEFT:
			board_move_cursor(b, action);
			break;
		case ACTION_REFRESH:
			system("clear");
			board_print(b);
			break;
		default:
			break;
	}
}

static int
stdin_buf_to_action(char **buf_ptr, int *buf_remain_len)
{
	struct {
		char buf[4];
		int len;
		int action;
	} buf_to_action_table[] = {
		{.buf = {0x1b, '[', 'A'}, .len = 3, .action = ACTION_MOVE_UP},
		{.buf = {0x1b, '[', 'B'}, .len = 3, .action = ACTION_MOVE_DOWN},
		{.buf = {0x1b, '[', 'C'}, .len = 3, .action = ACTION_MOVE_RIGHT},
		{.buf = {0x1b, '[', 'D'}, .len = 3, .action = ACTION_MOVE_LEFT},
		{.buf = {'X'}, .len = 1, .action = ACTION_FLAG},
		{.buf = {'x'}, .len = 1, .action = ACTION_FLAG},
		{.buf = {'Z'}, .len = 1, .action = ACTION_OPEN},
		{.buf = {'z'}, .len = 1, .action = ACTION_OPEN},
		{.buf = {'Q'}, .len = 1, .action = ACTION_QUIT},
		{.buf = {'q'}, .len = 1, .action = ACTION_QUIT},
		{.buf = {'R'}, .len = 1, .action = ACTION_REFRESH},
		{.buf = {'r'}, .len = 1, .action = ACTION_REFRESH},
	};
	int i;

	for (i = 0; i < ARRAY_SIZE(buf_to_action_table); i++)
	{
		int len;
		char *buf;

		len = buf_to_action_table[i].len;
		buf = buf_to_action_table[i].buf;

		if (memcmp(*buf_ptr, buf, len) == 0)
		{
			/* input match */
			*buf_ptr += len;
			*buf_remain_len -= len;
			return buf_to_action_table[i].action;
		}
	}

	*buf_remain_len = 0;
	return ACTION_NONE;
}

static void
timer_fd_start(int fd)
{
	struct itimerspec tmo = {0};
	tmo.it_value.tv_sec = 1;
	tmo.it_value.tv_nsec = 0;
	timerfd_settime(fd, 0, &tmo, NULL);
}

static void
termios_init(void)
{
	struct termios t;
	tcgetattr(0, &t);

	/* backup  */
	memcpy(&old_termios, &t, sizeof(t));

	t.c_lflag &= ~ECHO;
	t.c_lflag &= ~ICANON;
	tcsetattr(0, TCSANOW, &t);
}

static void
termios_reset(void)
{
	tcsetattr(0, TCSANOW, &old_termios);
}

int
main(int argc, char *argv[])
{
	parse_arg(argc, argv, &arg);

	termios_init();

	rand_seed_set(-1);

	game_board = board_create(arg.c, arg.r, arg.rate * arg.r * arg.c, arg.n_lives);
	timer_fd = timerfd_create(CLOCK_MONOTONIC, 0);

	system("clear");
	board_first_print(game_board);

	while (!board_should_quit(game_board))
	{
		int n;
		int fd_max = -1;;
		fd_set fds;

		FD_ZERO(&fds);

		FD_SET(STDIN_FILENO, &fds);
		fd_max = MAX(fd_max, STDIN_FILENO);
		FD_SET(timer_fd, &fds);
		fd_max = MAX(fd_max, timer_fd);

		n = select(fd_max + 1, &fds, NULL, NULL, NULL);
		if (n < 0)
		{
			break;
		}

		if (FD_ISSET(STDIN_FILENO, &fds))
		{
			char buf[32] = {0};
			int action;
			char *buf_ptr = buf;

			n = read(STDIN_FILENO, buf, sizeof(buf));
			while ((action = stdin_buf_to_action(&buf_ptr, &n)) != ACTION_NONE)
			{
				process_action(action, game_board);
			}
		}

		if (FD_ISSET(timer_fd, &fds))
		{
			timer_fd_start(timer_fd);
			board_update_ui_info(game_board);
		}

		board_blink_cursor_hide(game_board);
		fflush(stdout);
	}

	switch (game_board->state)
	{
		case BOARD_STATE_FINISHED:
			printf("Congratulations! You finished it.\n");
			break;
		case BOARD_STATE_GAME_OVER:
			printf("Game over!\n");
			break;
		case BOARD_STATE_USER_QUIT:
		default:
			printf("Bye!\n");
			break;
	}

	board_destroy(game_board);

	termios_reset();

	return 0;
}

