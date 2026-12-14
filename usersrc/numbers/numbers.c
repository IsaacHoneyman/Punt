#include "punt.h"
#include "unistd.h"
#include <stdio.h>
#include <stdlib.h>

static int score;
static int lives;

static void play() {
    static char buf[6];

    score = 0;
    lives = 3;

    while (lives > 0) {
        int num1 = (rand() % 90) + 10, num2 = (rand() % 90) + 10;
        int expected = num1 * num2;
        printf("\n%d * %d = ", num1, num2);
        read(0, buf, 6);
        int input = atoi(buf);

        if (input == expected) printf("Correct!\nScore %d | Lives %d\n", ++score, lives);
        else printf("Incorrect, expected: %d\nScore %d | Lives %d\n", expected, score, --lives);
    }

    printf("\nGame over, score %d\n", score);
}

int main() {
    srand(uptime_ms());

    printf("--- Punt Number Game ---\n");
    printf("Press enter to begin: ");
    read(0, NULL, 0);
    printf("\n");

    play();

    return 0;
}