#include <malloc.h> // memalign/free

#include <dma.h>
#include <dma_tags.h>
#include <gif_tags.h>
#include <packet.h>

#include <gs_psm.h>
#include <gs_gp.h> // GS_SET_*

#include <draw.h> // draw_log2
#include <graph.h> // graph_vram_allocate

#include <algorithm> // std::max

#include "common/gs.h"
#include "texture/texture.h"

static void __attribute__ ((noinline)) GenerateTexture4(u8* texture, u32 total_bytes)
{
  u32 pixel = 0;
  for (uint i = 0; i < total_bytes; i += 1)
  {
    const u8 lo = pixel & 0xF;
    const u8 hi = (pixel + 1) & 0xF;

    texture[i] = lo | (hi << 4);
    pixel += 2;

    if (pixel > 0xE)
    {
      pixel -= 0xE;
    }
  }
}

static void __attribute__ ((noinline)) GenerateTexture8(u8* texture, u32 total_bytes)
{
  u32 pixel = 0;
  for (uint i = 0; i < total_bytes; i += 1)
  {
    texture[i] = pixel & 0xFF;
    
    pixel += 1;

    if (pixel > 0xFE)
    {
      pixel = 0;
    }
  }
}

static void __attribute__ ((noinline)) GenerateTexture16(u8* texture, u32 total_bytes)
{
  u32 c = 0;
  for (uint i = 0; i < total_bytes; i += 2)
  {
    texture[i + 0] = c & 0x7FFF | 1 << 15;
    texture[i + 1] = c & 0x7FFF | 1 << 15;

    c += 0x10;

    if (c >= 0x7FFF)
    {
      c = 0;
    }
  }
}

static void __attribute__ ((noinline)) GenerateTexture24(u8* texture, u32 total_bytes)
{
  u32 c = 0;
  for (uint i = 0; i < total_bytes; i += 3)
  {
    texture[i + 0] = (c >> 0) & 0xFF;
    texture[i + 1] = (c >> 8) & 0xFF;
    texture[i + 2] = (c >> 16) & 0xFF;

    c += 0x3F;

    // wrap around 24 bits
    if (c >= 0xFFFFFF)
    {
      c = 0;
    }
  }
}

static void __attribute__ ((noinline)) GenerateTexture32(u8* texture, u32 total_bytes)
{
  u32 c = 0;
  for (uint i = 0; i < total_bytes; i += 4)
  {
    texture[i + 0] = (c >> 0) & 0xFF;
    texture[i + 1] = (c >> 8) & 0xFF;
    texture[i + 2] = (c >> 16) & 0xFF;
    texture[i + 3] = 0x80;

    c += 0xF1;

    // wrap around 24 bits (leave alpha alone)
    if (c >= 0xFFFFFF)
    {
      c = 0;
    }
  }
}

static uint PsmBpp(uint psm)
{
  switch (psm)
  {
  case GS_PSM_4:
  case GS_PSM_4HL:
  case GS_PSM_4HH:
    return 4;
  case GS_PSM_8:
  case GS_PSM_8H:
    return 8;
  case GS_PSM_16:
  case GS_PSM_16S:
  case GS_PSMZ_16:
  case GS_PSMZ_16S:
    return 16;
    break;
  case GS_PSM_24:
  case GS_PSMZ_24:
    return 24;
  case GS_PSM_32:
  case GS_PSMZ_32:
    return 32;
  default:
    break;
  }

  return 32;
}

qword_t* UploadTexture(qword_t* q, u8* data, uint qwc, uint base, uint bw, uint psm, uint width, uint height)
{
  // we can only process up to 0x7FFF qwc in one transfer
  uint block = qwc / GIF_BLOCK_SIZE;
  uint tail = qwc % GIF_BLOCK_SIZE;

  // AD + 4 registers
  DMATAG_CNT(q, 5, 0, 0, 0);
  q++;

  // 4 registers, 1 per nloop
  PACK_GIFTAG(q, GIF_SET_TAG(4, 0, 0, 0, GIF_FLG_PACKED, 1), GIF_REG_AD);
  q++;

  // addr + bw + psm
  PACK_GIFTAG(q, GS_SET_BITBLTBUF(0, 0, 0, base, bw, psm), GS_REG_BITBLTBUF);
  q++;

  // x/y offset for source (dest is not used for upload)
  // upper left -> lower right
  PACK_GIFTAG(q, GS_SET_TRXPOS(0, 0, 0, 0, 0), GS_REG_TRXPOS);
  q++;

  // width + height
  PACK_GIFTAG(q, GS_SET_TRXREG(width, height), GS_REG_TRXREG);
  q++;

  // CPU -> GPU
  PACK_GIFTAG(q, GS_SET_TRXDIR(0), GS_REG_TRXDIR);
  q++;

  // process full gif blocks
  while (block--)
  {
    // chain
    DMATAG_CNT(q, 1, 0, 0, 0);
    q++;

    // IMAGE tag
    PACK_GIFTAG(q, GIF_SET_TAG(GIF_BLOCK_SIZE, 0, 0, 0, GIF_FLG_IMAGE, 0), 0);
    q++;

    // data
    DMATAG_REF(q, GIF_BLOCK_SIZE, (uint)data, 0, 0, 0);
    q++;

    data += (GIF_BLOCK_SIZE * 16);
  }

  // no tail quadwords, transfer was aligned to 0x7FFF or less than 0x7FFF
  if (tail == 0)
  {
    return q;
  }

  // process remaining quadwords
  DMATAG_CNT(q, 1, 0, 0, 0);
  q++;

  // tail qwc
  PACK_GIFTAG(q, GIF_SET_TAG(tail, 0, 0, 0, GIF_FLG_IMAGE, 0), 0);
  q++;

  // tail data
  DMATAG_REF(q, tail, (uint)data, 0, 0, 0);
  q++;

  return q;
}

Texture::Texture(uint width, uint height, uint psm, uint cpsm)
  : m_width{ width }
  , m_height{ height }
  , m_psm{ psm }
  , m_clut_psm{ cpsm }
{
  Init();
}

Texture::~Texture()
{
  if (m_ptr)
  {
    free(m_ptr);
    m_ptr = nullptr;
  }

  if (m_clut_ptr)
  {
    free(m_clut_ptr);
    m_clut_ptr = nullptr;
  }
}

void Texture::Init()
{
  m_vram_ptr = graph_vram_allocate(Width(), Height(), Psm(), GRAPH_ALIGN_BLOCK);
  m_ptr = (u8*)memalign(128, ByteCount());

  if (IsPaletted())
  {
    m_clut_vram_ptr = graph_vram_allocate(ClutWidth(), ClutHeight(), ClutPsm(), GRAPH_ALIGN_BLOCK);
    m_clut_ptr = (u8*)memalign(128, ClutByteCount());
  }
}

uint Texture::Width() const
{
  return m_width;
}

uint Texture::WidthLog2() const
{
  return draw_log2(Width());
}

uint Texture::Height() const
{
  return m_height;
}

uint Texture::HeightLog2() const
{
  return draw_log2(Height());
}

uint Texture::Psm() const
{
  return m_psm;
}

uint Texture::ByteCount() const
{
  // TODO: 24 bit doesnt fit even in qw
  // but this is good enoug because ((16x16x24) / 8) % 16 = 0
  const uint bit_count = Width() * Height() * Bpp();

  return bit_count / 8;
}

uint Texture::QuadWordCount() const
{
  return ByteCount() / 16;
}

u8* Texture::Data()
{
  return m_ptr;
}

uint Texture::Bpp() const
{
  return PsmBpp(m_psm);
}

uint Texture::VramPtr() const
{
  return m_vram_ptr / 64;
}

uint Texture::BufferWidth() const
{
  return std::max<uint>(Width() / 64, 1);
}

u8* Texture::ClutData() const
{
  return m_clut_ptr;
}

bool Texture::IsPaletted() const
{
  switch (Psm())
  {
  case GS_PSM_8:
  case GS_PSM_8H:
  case GS_PSM_4:
  case GS_PSM_4HH:
  case GS_PSM_4HL:
    return true;
  }

  return false;
}

uint Texture::ClutWidth() const
{
  switch (Psm())
  {
  case GS_PSM_8:
  case GS_PSM_8H:
    return 16;
  case GS_PSM_4:
  case GS_PSM_4HH:
  case GS_PSM_4HL:
    return 8;
  }

  return 0;
}

uint Texture::ClutHeight() const
{
  switch (Psm())
  {
  case GS_PSM_8:
  case GS_PSM_8H:
    return 16;
  case GS_PSM_4:
  case GS_PSM_4HH:
  case GS_PSM_4HL:
    return 2;
  }

  return 0;
}

uint Texture::ClutPsm() const
{
  return m_clut_psm;
}

uint Texture::ClutByteCount() const
{
  uint total_bits = ClutWidth() * ClutHeight() * ClutBpp();
  
  return total_bits / 8;
}

uint Texture::ClutQuadWordCount() const
{
  return ClutByteCount() / 16;
}

uint Texture::ClutBpp() const
{
  return PsmBpp(m_clut_psm);
}

uint Texture::ClutVramPtr() const
{
  return m_clut_vram_ptr / 64;
}

void Texture::Generate()
{
  switch (Psm())
  {
  case GS_PSM_4:
  case GS_PSM_4HH:
  case GS_PSM_4HL:
    GenerateTexture4(Data(), ByteCount());
    break;
  case GS_PSM_8:
  case GS_PSM_8H:
    GenerateTexture8(Data(), ByteCount());
    break;
  case GS_PSM_16:
  case GS_PSM_16S:
  case GS_PSMZ_16:
  case GS_PSMZ_16S:
    GenerateTexture16(Data(), ByteCount());
    break;
  case GS_PSM_24:
  case GS_PSMZ_24:
    GenerateTexture24(Data(), ByteCount());
    break;
  case GS_PSM_32:
  case GS_PSMZ_32:
  default:
    GenerateTexture32(Data(), ByteCount());
    break;
  }

  if (!IsPaletted())
  {
    return;
  }

  if (ClutPsm() == GS_PSM_32)
  {
    GenerateTexture32(ClutData(), ClutByteCount());
  }
  else
  {
    GenerateTexture16(ClutData(), ClutByteCount());
  }
}

qword_t* Texture::Upload(qword_t* q)
{
  q = UploadTexture(q, Data(), QuadWordCount(), VramPtr(), BufferWidth(), Psm(), Width(), Height());

  if (!IsPaletted())
  {
    return q;
  }

  q = UploadTexture(q, ClutData(), ClutQuadWordCount(), ClutVramPtr(), 1, ClutPsm(), ClutWidth(), ClutHeight());

  return q;
}