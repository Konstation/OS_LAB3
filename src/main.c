#include <stdio.h>
#include <stdlib.h>
#include <pthread.h>
#include <time.h>
#include <unistd.h>
#include <math.h>

typedef struct {
	double re;
	double im;
} complex_t;

static int g_n;
static complex_t *g_a, *g_b, *g_c;
static int g_next_row = 0;
static int g_delay = 0;
static pthread_mutex_t g_row_mutex = PTHREAD_MUTEX_INITIALIZER;

static double now_sec(void)
{
	struct timespec ts;
	clock_gettime(CLOCK_MONOTONIC, &ts);
	return ts.tv_sec + ts.tv_nsec * 1e-9;
}

static void mul_row(const complex_t *a, const complex_t *b, complex_t *c, int row)
{
	for (int j = 0; j < g_n; j++) {
		double re = 0.0, im = 0.0;
		for (int k = 0; k < g_n; k++) {
			complex_t x = a[row * g_n + k];
			complex_t y = b[k * g_n + j];
			re += x.re * y.re - x.im * y.im;
			im += x.re * y.im + x.im * y.re;
		}
		c[row * g_n + j].re = re;
		c[row * g_n + j].im = im;
	}
}

static void *worker(void *arg)
{
	(void)arg;

	if (g_delay > 0)
		sleep(g_delay);

	for (;;) {
		pthread_mutex_lock(&g_row_mutex);
		int row = g_next_row++;
		pthread_mutex_unlock(&g_row_mutex);

		if (row >= g_n)
			break;

		mul_row(g_a, g_b, g_c, row);
	}
	return NULL;
}

static void fill_random(complex_t *m)
{
	for (int i = 0; i < g_n * g_n; i++) {
		m[i].re = (double)rand() / RAND_MAX * 2.0 - 1.0;
		m[i].im = (double)rand() / RAND_MAX * 2.0 - 1.0;
	}
}

int main(int argc, char **argv)
{
	g_n = 500;
	int max_threads = 4;
	int do_single = 0;
	int do_verify = 0;
	int opt;

	while ((opt = getopt(argc, argv, "n:t:d:sv")) != -1) {
		switch (opt) {
		case 'n':
			g_n = atoi(optarg);
			break;
		case 't':
			max_threads = atoi(optarg);
			break;
		case 'd':
			g_delay = atoi(optarg);
			break;
		case 's':
			do_single = 1;
			break;
		case 'v':
			do_verify = 1;
			do_single = 1;
			break;
		default:
			fprintf(stderr, "Usage: %s [-n N] [-t T] [-d SEC] [-s] [-v]\n", argv[0]);
			return 1;
		}
	}
	if (g_n <= 0 || max_threads <= 0 || g_delay < 0) {
		fprintf(stderr, "Invalid arguments\n");
		return 1;
	}

	g_a = malloc((size_t)g_n * g_n * sizeof(complex_t));
	g_b = malloc((size_t)g_n * g_n * sizeof(complex_t));
	g_c = malloc((size_t)g_n * g_n * sizeof(complex_t));
	if (!g_a || !g_b || !g_c) {
		fprintf(stderr, "malloc failed\n");
		return 1;
	}

	srand((unsigned)time(NULL));
	fill_random(g_a);
	fill_random(g_b);

	double t0 = now_sec();

	pthread_t *threads = malloc((size_t)max_threads * sizeof(pthread_t));
	if (!threads) {
		fprintf(stderr, "malloc failed\n");
		return 1;
	}
	for (int i = 0; i < max_threads; i++) {
		if (pthread_create(&threads[i], NULL, worker, NULL) != 0) {
			fprintf(stderr, "pthread_create failed\n");
			return 1;
		}
	}
	for (int i = 0; i < max_threads; i++)
		pthread_join(threads[i], NULL);
	free(threads);

	double t_par = now_sec() - t0;
	printf("parallel n=%d threads=%d time=%.4f\n", g_n, max_threads, t_par);

	if (do_single) {
		complex_t *c1 = malloc((size_t)g_n * g_n * sizeof(complex_t));
		if (!c1) {
			fprintf(stderr, "malloc failed\n");
			return 1;
		}

		t0 = now_sec();
		for (int i = 0; i < g_n; i++)
			mul_row(g_a, g_b, c1, i);
		double t_seq = now_sec() - t0;

		printf("single   n=%d threads=1 time=%.4f\n", g_n, t_seq);
		printf("speedup=%.3f efficiency=%.3f\n",
		       t_seq / t_par, t_seq / t_par / max_threads);

		if (do_verify) {
			double max_diff = 0.0;
			for (int i = 0; i < g_n * g_n; i++) {
				double d = fabs(g_c[i].re - c1[i].re) +
				           fabs(g_c[i].im - c1[i].im);
				if (d > max_diff)
					max_diff = d;
			}
			printf("max_diff=%.3e\n", max_diff);
		}
		free(c1);
	}

	free(g_a);
	free(g_b);
	free(g_c);
	return 0;
}
