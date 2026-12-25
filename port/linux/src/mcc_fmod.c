/*
MCC_FMOD.C

MCC's own Halo 1 maps name sounds of a sounds.map it does not ship: it plays
them from FMOD sound banks, halo1/sound/pc/<bank>.fsb, whose indexes beside
them (lst/<bank>.lst.bin) give each sound tag's name, the first of its
samples and how many they are:

- sounds_adpcm: the original effects, in the Xbox's own ADPCM blocks, a
  sample for each of the tag's permutations;
- the others, CELT (port/third_party/celt): dialogue, music and ambience, and
  Anniversary's effects, a sample for each take. A long take, which the tag
  splits into a chain of permutations, is one sample.

A bank is "FSB5", version 1: a header of 60 bytes, a table of its samples
(8 bytes each, and more where their first bit says), the names (none here) and
the samples.
A CELT sample is frames of 512, each after 0xF30DC317 and its size.

The pieces the game asks for are read, decoded and encoded on one thread, as
the Xbox's sounds are read from the disc: the game goes on meanwhile.
*/

#include "mcc_fmod.h"
void platform_log(const char *format, ...); /* sdl_platform.c */
#include "steam_workshop.h"
#include "xbox_adpcm.h"
#include "../../third_party/celt/celt_0110.h"
#define OPUS_BUILD 1
#include "../../third_party/celt/libcelt/celt.h"
#undef OPUS_BUILD

#include <SDL3/SDL.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* libcelt/modes.h's, which is CELT's own */
#define CELT_SIGNALLING_REQUEST 10003

#define BANK_HEADER_BYTES 60
#define BANK_SIGNATURE 0x35425346UL
#define BANK_MAXIMUM_SAMPLES 65536UL
#define INDEX_MAXIMUM_BYTES 0x400000L
#define FRAME_SIGNATURE 0xF30DC317UL
#define FRAME_HEADER_BYTES 8
#define FRAME_SAMPLES 512
#define FRAME_MAXIMUM_BYTES 1275
/* the frames decoded before a piece's first, for the decoder to settle */
#define FRAMES_BEFORE 24
#define QUEUE_MAXIMUM 1024

enum { _codec_ima_adpcm = 7, _codec_celt = 12 };

struct sample
{
	unsigned long offset;
	unsigned long size;
	unsigned long frames;
	unsigned long rate;
	int channels;
};

struct entry
{
	char *name;
	int first;
	int count;
};

struct bank
{
	const char *name;
	int tried;
	FILE *file;
	int codec;
	struct sample *samples;
	int sample_count;
	struct entry *entries;
	int entry_count;
};

struct job
{
	struct mcc_fmod_piece piece;
	unsigned long offset;
	unsigned long size;
	unsigned char *buffer;
	unsigned char *done;
};

/* in the order a name is looked for */
static struct bank banks[] =
{
	{ "sounds_adpcm" }, { "sounds_music" }, { "sounds_stream" }, { "sounds_dialogs" }, { "sounds_debug" }
};
#define BANK_COUNT (int)(sizeof(banks) / sizeof(banks[0]))

static struct
{
	SDL_Thread *thread;
	SDL_Mutex *lock;
	SDL_Condition *wake;
	SDL_Condition *idle;
	struct job jobs[QUEUE_MAXIMUM];
	int first, count, busy;
} reader;

static unsigned long word(const unsigned char *bytes)
{
	return (unsigned long)bytes[0] | (unsigned long)bytes[1] << 8 | (unsigned long)bytes[2] << 16 |
		(unsigned long)bytes[3] << 24;
}

/* ---------- the banks */

static int entry_order(const void *left, const void *right)
{
	return SDL_strcasecmp(((const struct entry *)left)->name, ((const struct entry *)right)->name);
}

static int index_read(struct bank *bank)
{
	char file[64], path[STEAM_WORKSHOP_PATH_SIZE];
	unsigned char *data = NULL;
	FILE *stream;
	long size, at = 8;
	unsigned long count, index;

	snprintf(file, sizeof(file), "lst/%s.lst.bin", bank->name);
	if (!steam_workshop_halo1_sound(file, path, sizeof(path)) || !(stream = fopen(path, "rb")))
		return 0;
	if (!fseek(stream, 0, SEEK_END) && (size = ftell(stream)) >= 8 && size <= INDEX_MAXIMUM_BYTES &&
		!fseek(stream, 0, SEEK_SET) && (data = malloc((size_t)size)) != NULL &&
		fread(data, 1, (size_t)size, stream) != (size_t)size)
	{
		free(data);
		data = NULL;
	}
	fclose(stream);
	if (!data)
		return 0;
	count = word(data + 4);
	/* (an entry has 13 bytes at least) */
	if (word(data) != 1 || count > (unsigned long)size / 13 ||
		!(bank->entries = calloc(count + 1, sizeof(*bank->entries))))
	{
		free(data);
		return 0;
	}
	for (index = 0; index < count; index++)
	{
		struct entry *entry = &bank->entries[bank->entry_count];
		unsigned long length, first, samples;

		if (size - at < 4 || (length = word(data + at)) < 1 || length > 512 ||
			(unsigned long)(size - at) < 12 + length || data[at + 4 + length - 1])
			break;
		first = word(data + at + 4 + length);
		samples = word(data + at + 8 + length);
		if (first <= (unsigned long)bank->sample_count && samples <= (unsigned long)bank->sample_count - first &&
			samples && (entry->name = malloc(length)) != NULL)
		{
			memcpy(entry->name, data + at + 4, length);
			entry->first = (int)first;
			entry->count = (int)samples;
			bank->entry_count++;
		}
		at += (long)(12 + length);
	}
	free(data);
	qsort(bank->entries, (size_t)bank->entry_count, sizeof(*bank->entries), entry_order);
	return bank->entry_count != 0;
}

static int samples_read(struct bank *bank)
{
	static const unsigned long rates[] =
	{
		4000, 8000, 11000, 11025, 16000, 22050, 24000, 32000, 44100, 48000
	};
	unsigned char header[BANK_HEADER_BYTES], *table;
	unsigned long count, table_bytes, data_bytes, base, at = 0, index;
	int good = 1;

	if (fread(header, 1, sizeof(header), bank->file) != sizeof(header) || word(header) != BANK_SIGNATURE ||
		word(header + 4) != 1)
		return 0;
	count = word(header + 8);
	table_bytes = word(header + 12);
	data_bytes = word(header + 20);
	bank->codec = (int)word(header + 24);
	if (!count || count > BANK_MAXIMUM_SAMPLES || table_bytes < count * 8 || table_bytes > 0x1000000UL ||
		word(header + 16) > 0x1000000UL || data_bytes > 0x7F000000UL ||
		(bank->codec != _codec_ima_adpcm && bank->codec != _codec_celt))
		return 0;
	base = BANK_HEADER_BYTES + table_bytes + word(header + 16);
	table = malloc(table_bytes);
	bank->samples = calloc(count, sizeof(*bank->samples));
	if (!table || !bank->samples || fread(table, 1, table_bytes, bank->file) != table_bytes)
		good = 0;
	for (index = 0; good && index < count; index++)
	{
		struct sample *sample = &bank->samples[index];
		unsigned long low, more;

		if (table_bytes - at < 8)
			break;
		low = word(table + at);
		sample->frames = word(table + at + 4) >> 2;
		at += 8;
		sample->channels = (int)(low >> 5 & 3) + 1;
		sample->rate = (low >> 1 & 15) < sizeof(rates) / sizeof(rates[0]) ? rates[low >> 1 & 15] : 0;
		sample->offset = (low >> 7) << 5;
		for (more = low & 1; more; )
		{
			unsigned long chunk;

			if (table_bytes - at < 4)
				break;
			chunk = word(table + at);
			at += 4;
			if ((chunk >> 1 & 0xFFFFFF) > table_bytes - at)
				break;
			at += chunk >> 1 & 0xFFFFFF;
			more = chunk & 1;
		}
		if (more)
			break;
		if (sample->offset > data_bytes)
			sample->offset = data_bytes;
		if (index)
		{
			struct sample *before = &bank->samples[index - 1];

			before->size = sample->offset > before->offset - base ? sample->offset - (before->offset - base) : 0;
		}
		sample->size = data_bytes - sample->offset;
		sample->offset += base;
		/* (one no one can play) */
		if (sample->channels > 2 || sample->frames > 0x4000000UL)
			sample->frames = 0;
	}
	good = good && index == count;
	free(table);
	bank->sample_count = good ? (int)count : 0;
	return good;
}

static int bank_open(struct bank *bank)
{
	char file[64], path[STEAM_WORKSHOP_PATH_SIZE];

	if (!bank->tried)
	{
		bank->tried = 1;
		snprintf(file, sizeof(file), "%s.fsb", bank->name);
		if (steam_workshop_halo1_sound(file, path, sizeof(path)))
			bank->file = fopen(path, "rb");
		if (bank->file && (!samples_read(bank) || !index_read(bank)))
		{
			platform_log("MCC sounds: %s cannot be read; its sounds are silent", path);
			bank->entry_count = 0;
		}
		else if (bank->file)
			platform_log("MCC sounds: %s: %d sounds", path, bank->entry_count);
	}
	return bank->entry_count != 0;
}

static int bank_find(const char *name, int permutations, int takes, struct mcc_fmod_sound *sound)
{
	struct entry key;
	int index;

	key.name = (char *)name;
	for (index = 0; index < BANK_COUNT; index++)
	{
		const struct entry *entry = bank_open(&banks[index]) ? bsearch(&key, banks[index].entries,
			(size_t)banks[index].entry_count, sizeof(key), entry_order) : NULL;

		if (entry && (!permutations || entry->count == permutations || entry->count == takes))
		{
			sound->bank = index;
			sound->first = entry->first;
			sound->count = entry->count;
			return 1;
		}
	}
	return 0;
}

int mcc_fmod_find(const char *tag_name, int permutations, int takes, struct mcc_fmod_sound *sound)
{
	static const char *const originals[][2] =
	{
		{ "sound\\sfx\\", "sound\\old_sfx\\" },
		{ "sound\\music\\", "sound\\old_music\\music\\" },
		{ "sound\\sinomatixx", "sound\\old_music\\sinomatixx" }
	};
	char name[512];
	int index;

	for (index = 0; index < (int)(sizeof(originals) / sizeof(originals[0])); index++)
	{
		size_t length = strlen(originals[index][0]);

		if (SDL_strncasecmp(tag_name, originals[index][0], length))
			continue;
		snprintf(name, sizeof(name), "%s%s", originals[index][1], tag_name + length);
		if (bank_find(name, permutations, takes, sound))
			return 1;
	}
	return bank_find(tag_name, 0, 0, sound);
}

static const struct sample *sample_get(int bank, int sample)
{
	return bank >= 0 && bank < BANK_COUNT && sample >= 0 && sample < banks[bank].sample_count &&
		banks[bank].samples[sample].frames && banks[bank].samples[sample].rate ? &banks[bank].samples[sample] : NULL;
}

unsigned long mcc_fmod_frames(int bank, int index, unsigned long rate)
{
	const struct sample *sample = sample_get(bank, index);

	return sample ? (unsigned long)((unsigned long long)sample->frames * rate / sample->rate) : 0;
}

unsigned long mcc_fmod_size(const struct mcc_fmod_piece *piece)
{
	return (piece->frames + XBOX_ADPCM_BLOCK_SAMPLES - 1) / XBOX_ADPCM_BLOCK_SAMPLES * XBOX_ADPCM_BLOCK_BYTES *
		(unsigned long)piece->channels;
}

/* ---------- reading */

/* a sample's own frames from start on, interleaved; what is missing stays as
it is (silent) */
static void celt_frames(struct bank *bank, const struct sample *sample, unsigned long start, unsigned long frames,
	short *out)
{
	unsigned char header[FRAME_HEADER_BYTES], data[FRAME_MAXIMUM_BYTES];
	short decoded[FRAME_SAMPLES * 2];
	unsigned long stride, frame, last, skip = start / FRAME_SAMPLES;
	CELTMode *mode;
	CELTDecoder *decoder;
	int problem = 0;

	if (fseek(bank->file, (long)sample->offset, SEEK_SET) || fread(header, 1, sizeof(header), bank->file) !=
		sizeof(header) || word(header) != FRAME_SIGNATURE || word(header + 4) > FRAME_MAXIMUM_BYTES)
		return;
	/* (every frame of a sample has the same size) */
	stride = FRAME_HEADER_BYTES + word(header + 4);
	frame = skip > FRAMES_BEFORE ? skip - FRAMES_BEFORE : 0;
	last = (start + frames + FRAME_SAMPLES - 1) / FRAME_SAMPLES;
	mode = celt_mode_create((celt_int32)sample->rate, FRAME_SAMPLES, &problem);
	decoder = mode ? celt_decoder_create_custom(mode, sample->channels, &problem) : NULL;
	if (decoder && celt_decoder_ctl(decoder, CELT_SIGNALLING_REQUEST, (celt_int32)0) == CELT_OK &&
		!fseek(bank->file, (long)(sample->offset + frame * stride), SEEK_SET))
	{
		for (; frame < last && (frame + 1) * stride <= sample->size; frame++)
		{
			unsigned long at = frame * FRAME_SAMPLES, from, to;

			if (fread(header, 1, sizeof(header), bank->file) != sizeof(header) ||
				word(header) != FRAME_SIGNATURE || word(header + 4) != stride - FRAME_HEADER_BYTES ||
				fread(data, 1, stride - FRAME_HEADER_BYTES, bank->file) != stride - FRAME_HEADER_BYTES ||
				celt_decode(decoder, data, (int)(stride - FRAME_HEADER_BYTES), decoded, FRAME_SAMPLES) < 0)
				break;
			from = at < start ? start - at : 0;
			to = at + FRAME_SAMPLES > start + frames ? start + frames - at : FRAME_SAMPLES;
			if (from < to)
			{
				memcpy(out + (at + from - start) * (unsigned long)sample->channels,
					decoded + from * (unsigned long)sample->channels,
					(to - from) * (unsigned long)sample->channels * sizeof(short));
			}
		}
	}
	if (decoder)
		celt_decoder_destroy(decoder);
	if (mode)
		celt_mode_destroy(mode);
}

static void adpcm_frames(struct bank *bank, const struct sample *sample, unsigned long start, unsigned long frames,
	short *out)
{
	unsigned char block[XBOX_ADPCM_BLOCK_BYTES * 2];
	short decoded[XBOX_ADPCM_BLOCK_SAMPLES * 2];
	unsigned long channels = (unsigned long)sample->channels, bytes = XBOX_ADPCM_BLOCK_BYTES * channels;
	unsigned long index = start / XBOX_ADPCM_BLOCK_SAMPLES;

	if (fseek(bank->file, (long)(sample->offset + index * bytes), SEEK_SET))
		return;
	for (; index * XBOX_ADPCM_BLOCK_SAMPLES < start + frames && (index + 1) * bytes <= sample->size; index++)
	{
		unsigned long at = index * XBOX_ADPCM_BLOCK_SAMPLES, frame;

		if (fread(block, 1, bytes, bank->file) != bytes || !xbox_adpcm_decode_block(block, channels, decoded, 1))
			break;
		for (frame = at < start ? start - at : 0; frame < XBOX_ADPCM_BLOCK_SAMPLES && at + frame < start + frames;
			frame++)
			memcpy(out + (at + frame - start) * channels, decoded + frame * channels, channels * sizeof(short));
	}
}

/* one of the output's frames, from the sample's: the same, or between two,
smoothed over the frames it stands for */
static int resampled(const short *in, unsigned long count, unsigned long sample_channels, unsigned long channel,
	unsigned long channels, unsigned long long position, unsigned long rate, unsigned long in_rate)
{
	unsigned long first = (unsigned long)(position / rate), width = in_rate > rate ? (in_rate + rate - 1) / rate : 1;
	unsigned long index, taken = 0;
	long sum = 0;

	for (index = first; index < first + width && index < count; index++, taken++)
	{
		if (sample_channels == 1)
			sum += in[index];
		else if (channels == 1)
			sum += (in[index * 2] + in[index * 2 + 1]) / 2;
		else
			sum += in[index * 2 + channel];
	}
	return taken ? (int)(sum / (long)taken) : 0;
}

static void piece_read(const struct mcc_fmod_piece *piece, unsigned char *out)
{
	const struct sample *sample = sample_get(piece->bank, piece->sample);
	struct bank *bank;
	unsigned long channels = (unsigned long)piece->channels, size = mcc_fmod_size(piece), start, count, block;
	short *in;
	int steps[2] = { 0, 0 };

	memset(out, 0, size);
	if (!sample)
		return;
	bank = &banks[piece->bank];
	/* the original effects, as they are */
	if (bank->codec == _codec_ima_adpcm && sample->channels == piece->channels && sample->rate == piece->rate &&
		piece->start % XBOX_ADPCM_BLOCK_SAMPLES == 0)
	{
		unsigned long at = piece->start / XBOX_ADPCM_BLOCK_SAMPLES * XBOX_ADPCM_BLOCK_BYTES * channels;

		if (at < sample->size && !fseek(bank->file, (long)(sample->offset + at), SEEK_SET) &&
			fread(out, 1, size < sample->size - at ? size : sample->size - at, bank->file) == 0)
			memset(out, 0, size);
		return;
	}
	start = (unsigned long)((unsigned long long)piece->start * sample->rate / piece->rate);
	count = (unsigned long)((unsigned long long)piece->frames * sample->rate / piece->rate) + 2;
	in = calloc(count, (size_t)sample->channels * sizeof(short));
	if (!in)
		return;
	if (bank->codec == _codec_celt)
		celt_frames(bank, sample, start, count, in);
	else
		adpcm_frames(bank, sample, start, count, in);
	for (block = 0; block * XBOX_ADPCM_BLOCK_SAMPLES < piece->frames; block++)
	{
		short samples[XBOX_ADPCM_BLOCK_SAMPLES * 2];
		unsigned long frame, channel, first = block * XBOX_ADPCM_BLOCK_SAMPLES;

		for (frame = 0; frame < XBOX_ADPCM_BLOCK_SAMPLES; frame++)
		{
			for (channel = 0; channel < channels; channel++)
			{
				samples[frame * channels + channel] = first + frame >= piece->frames ? 0 : (short)resampled(in, count,
					(unsigned long)sample->channels, channel, channels,
					(unsigned long long)(first + frame) * sample->rate, piece->rate, sample->rate);
			}
		}
		xbox_adpcm_encode_block(samples, XBOX_ADPCM_BLOCK_SAMPLES, channels, steps,
			out + block * XBOX_ADPCM_BLOCK_BYTES * channels);
	}
	free(in);
}

static void job_do(const struct job *job)
{
	unsigned long size = mcc_fmod_size(&job->piece);

	memset(job->buffer, 0, job->size);
	if (!job->offset && job->size >= size)
		piece_read(&job->piece, job->buffer);
	else if (job->offset < size)
	{
		unsigned char *whole = malloc(size);

		if (whole)
		{
			piece_read(&job->piece, whole);
			memcpy(job->buffer, whole + job->offset, job->size < size - job->offset ? job->size : size - job->offset);
			free(whole);
		}
	}
	SDL_MemoryBarrierRelease();
	*(volatile unsigned char *)job->done = 1;
}

static int SDLCALL reader_main(void *data)
{
	(void)data;
	SDL_LockMutex(reader.lock);
	for (;;)
	{
		struct job job;

		while (!reader.count)
		{
			SDL_BroadcastCondition(reader.idle);
			SDL_WaitCondition(reader.wake, reader.lock);
		}
		job = reader.jobs[reader.first];
		reader.first = (reader.first + 1) % QUEUE_MAXIMUM;
		reader.count--;
		reader.busy = 1;
		SDL_UnlockMutex(reader.lock);
		job_do(&job);
		SDL_LockMutex(reader.lock);
		reader.busy = 0;
	}
	return 0;
}

void mcc_fmod_read(const struct mcc_fmod_piece *piece, unsigned long offset, void *buffer, unsigned long size,
	unsigned char *done)
{
	struct job job;

	job.piece = *piece;
	job.offset = offset;
	job.size = size;
	job.buffer = buffer;
	job.done = done;
	if (!reader.lock)
	{
		reader.lock = SDL_CreateMutex();
		reader.wake = SDL_CreateCondition();
		reader.idle = SDL_CreateCondition();
		reader.thread = SDL_CreateThread(reader_main, "MCC sounds", NULL);
	}
	*(volatile unsigned char *)done = 0;
	if (reader.thread)
	{
		int queued;

		SDL_LockMutex(reader.lock);
		queued = reader.count < QUEUE_MAXIMUM;
		if (queued)
		{
			reader.jobs[(reader.first + reader.count) % QUEUE_MAXIMUM] = job;
			reader.count++;
			SDL_SignalCondition(reader.wake);
		}
		SDL_UnlockMutex(reader.lock);
		if (queued)
			return;
		mcc_fmod_finish();
	}
	job_do(&job);
}

void mcc_fmod_finish(void)
{
	if (!reader.thread)
		return;
	SDL_LockMutex(reader.lock);
	while (reader.count || reader.busy)
		SDL_WaitCondition(reader.idle, reader.lock);
	SDL_UnlockMutex(reader.lock);
}
