/*
 * Descompresor DEFLATE (RFC 1951) autocontenido, basado en el algoritmo
 * de referencia "puff" de Mark Adler (dominio publico). Se apoya en tablas
 * canonicas de Huffman y no requiere dependencias externas.
 */
#include "milector/inflate.h"

#include <string.h>

#define MAXBITS 15
#define MAXLCODES 286
#define MAXDCODES 30
#define MAXCODES (MAXLCODES + MAXDCODES)
#define FIXLCODES 288

typedef struct
{
    const unsigned char *in;
    size_t in_len;
    size_t in_pos;
    int bit_buf;
    int bit_cnt;
    unsigned char *out;
    size_t out_cap;
    size_t out_pos;
} inflate_state;

typedef struct
{
    short *count;
    short *symbol;
} huffman;

static int bits(inflate_state *s, int need)
{
    long val = s->bit_buf;
    while (s->bit_cnt < need)
    {
        if (s->in_pos == s->in_len)
        {
            return -1;
        }
        val |= (long)s->in[s->in_pos++] << s->bit_cnt;
        s->bit_cnt += 8;
    }
    s->bit_buf = (int)(val >> need);
    s->bit_cnt -= need;
    return (int)(val & ((1L << need) - 1));
}

static int decode(inflate_state *s, const huffman *h)
{
    int len;
    int code = 0;
    int first = 0;
    int index = 0;

    for (len = 1; len <= MAXBITS; len++)
    {
        int bit = bits(s, 1);
        if (bit < 0)
        {
            return -1;
        }
        code |= bit;
        int count = h->count[len];
        if (code - count < first)
        {
            return h->symbol[index + (code - first)];
        }
        index += count;
        first += count;
        first <<= 1;
        code <<= 1;
    }
    return -10;
}

static int construct(huffman *h, const short *length, int n)
{
    short offs[MAXBITS + 1];
    int symbol;
    int len;
    int left;

    for (len = 0; len <= MAXBITS; len++)
    {
        h->count[len] = 0;
    }
    for (symbol = 0; symbol < n; symbol++)
    {
        h->count[length[symbol]]++;
    }
    if (h->count[0] == n)
    {
        return 0;
    }

    left = 1;
    for (len = 1; len <= MAXBITS; len++)
    {
        left <<= 1;
        left -= h->count[len];
        if (left < 0)
        {
            return left;
        }
    }

    offs[1] = 0;
    for (len = 1; len < MAXBITS; len++)
    {
        offs[len + 1] = (short)(offs[len] + h->count[len]);
    }
    for (symbol = 0; symbol < n; symbol++)
    {
        if (length[symbol] != 0)
        {
            h->symbol[offs[length[symbol]]++] = (short)symbol;
        }
    }
    return left;
}

static const short length_base[29] =
{
    3, 4, 5, 6, 7, 8, 9, 10, 11, 13, 15, 17, 19, 23, 27,
    31, 35, 43, 51, 59, 67, 83, 99, 115, 131, 163, 195, 227, 258
};
static const short length_extra[29] =
{
    0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 2, 2, 2,
    2, 3, 3, 3, 3, 4, 4, 4, 4, 5, 5, 5, 5, 0
};
static const short dist_base[30] =
{
    1, 2, 3, 4, 5, 7, 9, 13, 17, 25, 33, 49, 65, 97, 129,
    193, 257, 385, 513, 769, 1025, 1537, 2049, 3073, 4097,
    6145, 8193, 12289, 16385, 24577
};
static const short dist_extra[30] =
{
    0, 0, 0, 0, 1, 1, 2, 2, 3, 3, 4, 4, 5, 5, 6,
    6, 7, 7, 8, 8, 9, 9, 10, 10, 11, 11, 12, 12, 13, 13
};

static int out_byte(inflate_state *s, unsigned value)
{
    if (s->out_pos >= s->out_cap)
    {
        return -1;
    }
    s->out[s->out_pos++] = (unsigned char)value;
    return 0;
}

static int codes(inflate_state *s, const huffman *lencode,
                 const huffman *distcode)
{
    for (;;)
    {
        int symbol = decode(s, lencode);
        if (symbol < 0)
        {
            return symbol;
        }
        if (symbol < 256)
        {
            if (out_byte(s, (unsigned)symbol) != 0)
            {
                return -1;
            }
        }
        else if (symbol == 256)
        {
            return 0;
        }
        else
        {
            unsigned len;
            unsigned dist;
            int extra;
            int value;

            symbol -= 257;
            if (symbol >= 29)
            {
                return -9;
            }
            len = (unsigned)length_base[symbol];
            extra = length_extra[symbol];
            if (extra > 0)
            {
                value = bits(s, extra);
                if (value < 0)
                {
                    return -1;
                }
                len += (unsigned)value;
            }

            symbol = decode(s, distcode);
            if (symbol < 0)
            {
                return symbol;
            }
            dist = (unsigned)dist_base[symbol];
            extra = dist_extra[symbol];
            if (extra > 0)
            {
                value = bits(s, extra);
                if (value < 0)
                {
                    return -1;
                }
                dist += (unsigned)value;
            }
            if (dist > s->out_pos)
            {
                return -11;
            }
            while (len-- > 0)
            {
                if (out_byte(s, s->out[s->out_pos - dist]) != 0)
                {
                    return -1;
                }
            }
        }
    }
}

static int stored_block(inflate_state *s)
{
    s->bit_buf = 0;
    s->bit_cnt = 0;

    int value = bits(s, 16);
    if (value < 0)
    {
        return -1;
    }
    unsigned len = (unsigned)value;
    value = bits(s, 16);
    if (value < 0)
    {
        return -1;
    }
    if ((unsigned)value != (len ^ 0xffffu))
    {
        return -2;
    }

    for (unsigned i = 0; i < len; i++)
    {
        if (s->in_pos >= s->in_len)
        {
            return -1;
        }
        if (out_byte(s, s->in[s->in_pos++]) != 0)
        {
            return -1;
        }
    }
    return 0;
}

static int fixed_block(inflate_state *s)
{
    short lencnt[MAXBITS + 1];
    short lensym[FIXLCODES];
    short distcnt[MAXBITS + 1];
    short distsym[MAXDCODES];
    short lengths[FIXLCODES];
    huffman lencode = { lencnt, lensym };
    huffman distcode = { distcnt, distsym };
    int symbol;

    for (symbol = 0; symbol < 144; symbol++)
    {
        lengths[symbol] = 8;
    }
    for (; symbol < 256; symbol++)
    {
        lengths[symbol] = 9;
    }
    for (; symbol < 280; symbol++)
    {
        lengths[symbol] = 7;
    }
    for (; symbol < FIXLCODES; symbol++)
    {
        lengths[symbol] = 8;
    }
    construct(&lencode, lengths, FIXLCODES);

    for (symbol = 0; symbol < MAXDCODES; symbol++)
    {
        lengths[symbol] = 5;
    }
    construct(&distcode, lengths, MAXDCODES);

    return codes(s, &lencode, &distcode);
}

static int dynamic_block(inflate_state *s)
{
    short lengths[MAXCODES];
    short lencnt[MAXBITS + 1];
    short lensym[MAXLCODES];
    short distcnt[MAXBITS + 1];
    short distsym[MAXDCODES];
    huffman lencode = { lencnt, lensym };
    huffman distcode = { distcnt, distsym };
    static const short order[19] =
    {
        16, 17, 18, 0, 8, 7, 9, 6, 10, 5, 11, 4, 12, 3, 13, 2, 14, 1, 15
    };
    int nlen;
    int ndist;
    int ncode;
    int index;
    int err;
    int value;

    value = bits(s, 5);
    if (value < 0) return -1;
    nlen = value + 257;
    value = bits(s, 5);
    if (value < 0) return -1;
    ndist = value + 1;
    value = bits(s, 4);
    if (value < 0) return -1;
    ncode = value + 4;
    if (nlen > MAXLCODES || ndist > MAXDCODES)
    {
        return -3;
    }

    for (index = 0; index < ncode; index++)
    {
        value = bits(s, 3);
        if (value < 0) return -1;
        lengths[order[index]] = (short)value;
    }
    for (; index < 19; index++)
    {
        lengths[order[index]] = 0;
    }

    err = construct(&lencode, lengths, 19);
    if (err != 0)
    {
        return -4;
    }

    index = 0;
    while (index < nlen + ndist)
    {
        int symbol = decode(s, &lencode);
        if (symbol < 0)
        {
            return symbol;
        }
        if (symbol < 16)
        {
            lengths[index++] = (short)symbol;
        }
        else
        {
            int len = 0;
            if (symbol == 16)
            {
                if (index == 0)
                {
                    return -5;
                }
                len = lengths[index - 1];
                value = bits(s, 2);
                if (value < 0) return -1;
                symbol = 3 + value;
            }
            else if (symbol == 17)
            {
                value = bits(s, 3);
                if (value < 0) return -1;
                symbol = 3 + value;
            }
            else
            {
                value = bits(s, 7);
                if (value < 0) return -1;
                symbol = 11 + value;
            }
            if (index + symbol > nlen + ndist)
            {
                return -6;
            }
            while (symbol-- > 0)
            {
                lengths[index++] = (short)len;
            }
        }
    }

    if (lengths[256] == 0)
    {
        return -9;
    }
    err = construct(&lencode, lengths, nlen);
    if (err != 0 &&
            (err < 0 || nlen != lencode.count[0] + lencode.count[1]))
    {
        return -7;
    }
    err = construct(&distcode, lengths + nlen, ndist);
    if (err != 0 &&
            (err < 0 || ndist != distcode.count[0] + distcode.count[1]))
    {
        return -8;
    }
    return codes(s, &lencode, &distcode);
}

milector_error milector_inflate(const unsigned char *in, size_t in_size,
                                unsigned char *out, size_t out_cap,
                                size_t *out_size)
{
    if (in == NULL || out == NULL)
    {
        return MILECTOR_ERR_INVALID_ARGUMENT;
    }

    inflate_state state;
    memset(&state, 0, sizeof state);
    state.in = in;
    state.in_len = in_size;
    state.out = out;
    state.out_cap = out_cap;

    int last;
    int err = 0;
    do
    {
        last = bits(&state, 1);
        if (last < 0)
        {
            err = -1;
            break;
        }
        int type = bits(&state, 2);
        if (type < 0)
        {
            err = -1;
            break;
        }
        if (type == 0)
        {
            err = stored_block(&state);
        }
        else if (type == 1)
        {
            err = fixed_block(&state);
        }
        else if (type == 2)
        {
            err = dynamic_block(&state);
        }
        else
        {
            err = -3;
        }
        if (err != 0)
        {
            break;
        }
    }
    while (!last);

    if (err != 0)
    {
        return MILECTOR_ERR_FORMAT;
    }
    if (out_size != NULL)
    {
        *out_size = state.out_pos;
    }
    return MILECTOR_OK;
}
