/*
MCC_FMOD.H

The sounds of the installed Master Chief Collection's Halo 1, from its FMOD
banks (mcc_fmod.c).
*/

#ifndef MCC_FMOD_H
#define MCC_FMOD_H

/* a sound of the banks: the first of its samples and how many */
struct mcc_fmod_sound
{
	int bank;
	int first;
	int count;
};

/* a piece of a sample, to be made into the Xbox ADPCM the game plays: from
frame start of the output's rate, frames long */
struct mcc_fmod_piece
{
	int bank;
	int sample;
	int channels;
	unsigned long rate;
	unsigned long start;
	unsigned long frames;
};

/* the sound of a tag's name, the original of 2001 rather than Anniversary's
where MCC has it with permutations or takes samples: 0 for none */
int mcc_fmod_find(const char *tag_name, int permutations, int takes, struct mcc_fmod_sound *sound);
/* a sample's length in frames at a rate; 0 if it cannot be played */
unsigned long mcc_fmod_frames(int bank, int sample, unsigned long rate);
/* a piece's size in bytes */
unsigned long mcc_fmod_size(const struct mcc_fmod_piece *piece);
/* reads a piece into buffer on a thread of its own, then sets *done; what
cannot be read is silent */
void mcc_fmod_read(const struct mcc_fmod_piece *piece, unsigned long offset, void *buffer, unsigned long size,
	unsigned char *done);
/* returns once every read has been done */
void mcc_fmod_finish(void);

#endif
