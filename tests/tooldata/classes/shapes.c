/* C types; the line numbers are part of the tests. */
struct point {
	int x;
	int y;
};

typedef struct point point_t;

typedef struct {
	int signals;
	struct point center;
} circle_t;

typedef struct {
	int cells;
} *grid_p;

typedef enum { RED, GREEN } color_t;

union value {
	int number;
	char *text;
};

#define BOX(type) \
	struct type##_box { type item; };
