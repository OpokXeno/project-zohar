/*
 * OV04 original TU 21: 0x00aa3d40..0x00aa4248 (5 functions)
 */
#include "common.h"
#include "ov04/option_state.h"
#include "ov04/best_records.h"
#include "ov04/transform_pool.h"

/* Best times are counted in frames at 30 per second. */
#define FRAMES_PER_SECOND 30
/* The best time of a row shows minutes, seconds and hundredths: three digit fields. */
#define BEST_TIME_FIELD_COUNT 3
/* A best score shows four decimal digits. */
#define BEST_SCORE_DIGIT_COUNT 4
/* The best records: per stage, five rows; a row with no result holds BEST_RECORD_EMPTY. */

/* Puts a time into the best times of stage (ascending, five rows) and returns its row, or -1 when it is not among the
   five best. */
s16 x3_bestTimeInsert(s16 stage, s16 time) {
    s32 i;
    s16 row = -1;

    for (i = 0; i < BEST_RECORD_ROWS; i++) {
        if (time < x3_gOptionWords.bestTimeFrames[stage][i] ||
            x3_gOptionWords.bestTimeFrames[stage][i] == BEST_RECORD_EMPTY) {
            row = i;
            break;
        }
    }
    if (row != -1) {
        for (i = BEST_RECORD_ROWS - 1; i > row; i--) {
            x3_gOptionWords.bestTimeFrames[stage][i] = x3_gOptionWords.bestTimeFrames[stage][i - 1];
        }
        x3_gOptionWords.bestTimeFrames[stage][row] = time;
    }
    return row;
}

/* Puts a score into the best scores of stage (descending, five rows); returns the row, or -1 when it is not among the
   five best. */
s16 x3_bestScoreInsert(s16 stage, s16 score) {
    s32 i;
    s16 row = -1;

    for (i = 0; i < BEST_RECORD_ROWS; i++) {
        if (score > x3_gOptionWords.bestScores[stage][i] || x3_gOptionWords.bestScores[stage][i] == BEST_RECORD_EMPTY) {
            row = i;
            break;
        }
    }
    if (row != -1) {
        for (i = BEST_RECORD_ROWS - 1; i > row; i--) {
            x3_gOptionWords.bestScores[stage][i] = x3_gOptionWords.bestScores[stage][i - 1];
        }
        x3_gOptionWords.bestScores[stage][row] = score;
    }
    return row;
}

/* Writes the best times of stage over the digits of text, dashes where there is none. */
void x3_bestTimesFormat(s16 stage, char *text, s16 length) {
    s32 i;
    s32 j;
    s16 secondsAndHundredths[2];

    for (i = 0; i < BEST_RECORD_ROWS; i++) {
        s16 time = x3_gOptionWords.bestTimeFrames[stage][i];

        if (time == BEST_RECORD_EMPTY) {
            for (j = 0; j < BEST_TIME_FIELD_COUNT; j++) {
                text[x3_gBestTimesDigitOffsets[i][j]] = text[x3_gBestTimesDigitOffsets[i][j] + 1] = '-';
            }
        } else {
            s32 minutes = time / (FRAMES_PER_SECOND * SECONDS_PER_MINUTE);

            secondsAndHundredths[0] = time / FRAMES_PER_SECOND % SECONDS_PER_MINUTE;
            secondsAndHundredths[1] = (int)((f32)(time % FRAMES_PER_SECOND) / FRAMES_PER_SECOND * 100.0f);
            text[x3_gBestTimesDigitOffsets[i][0]] = minutes / 10 + '0';
            text[x3_gBestTimesDigitOffsets[i][0] + 1] = minutes % 10 + '0';
            text[x3_gBestTimesDigitOffsets[i][1]] = secondsAndHundredths[0] / 10 + '0';
            text[x3_gBestTimesDigitOffsets[i][1] + 1] = secondsAndHundredths[0] % 10 + '0';
            text[x3_gBestTimesDigitOffsets[i][2]] = secondsAndHundredths[1] / 10 + '0';
            text[x3_gBestTimesDigitOffsets[i][2] + 1] = secondsAndHundredths[1] % 10 + '0';
        }
    }
}

/* As bestTimesFormat, for the scores. */
void x3_bestScoresFormat(s16 stage, char *text, s16 length) {
    s32 i;
    s32 j;

    for (i = 0; i < BEST_RECORD_ROWS; i++) {
        s32 score = x3_gOptionWords.bestScores[stage][i];

        if (score == BEST_RECORD_EMPTY) {
            for (j = 0; j < BEST_SCORE_DIGIT_COUNT; j++) {
                text[x3_gBestScoresDigitOffsets[i] + j] = '-';
            }
        } else {
            text[x3_gBestScoresDigitOffsets[i]] = score / 1000 % 10 + '0';
            text[x3_gBestScoresDigitOffsets[i] + 1] = score / 100 % 10 + '0';
            text[x3_gBestScoresDigitOffsets[i] + 2] = score / 10 % 10 + '0';
            text[x3_gBestScoresDigitOffsets[i] + 3] = score % 10 + '0';
        }
    }
}

/* Clears the best times and scores of every stage. */
void x3_bestRecordsClear(void) {
    s32 stage;
    s32 row;

    for (stage = 0; stage < BEST_RECORD_STAGES; stage++) {
        for (row = 0; row < BEST_RECORD_ROWS; row++) {
            x3_gOptionWords.bestTimeFrames[stage][row] = BEST_RECORD_EMPTY;
            x3_gOptionWords.bestScores[stage][row] = BEST_RECORD_EMPTY;
        }
    }
}
