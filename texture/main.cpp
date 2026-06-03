#include <stdlib.h>
#include <stdio.h>

#include <kernel.h>
#include <malloc.h>

#include <dma.h>
#include <dma_tags.h>
#include <gif_tags.h>
#include <packet.h>

#include <gs_psm.h>
#include <gs_gp.h> // GS_SET_*
#include <gs_privileged.h> // GS_SET* for priv reg

#include <graph.h>
#include <draw.h>

#include <debug.h>
#include <sifrpc.h>

#include <array>
#include <algorithm>

#include "texture.h"

using uint = unsigned int;

static constexpr uint FB_WIDTH = 640;
static constexpr uint FB_HEIGHT = 448;
static constexpr uint FB_CPSM = GS_PSM_32;
static constexpr uint FB_ZPSM = GS_ZBUF_32;

// Emulators dont really need TEXFLUSH
// There usually isn't a texture cache and all writes are direct to memory
// But on real hw this is required to flush the cache
qword_t* FlushTextureBuffer(qword_t* q)
{
  DMATAG_END(q, 2, 0, 0, 0);
  q++;

  PACK_GIFTAG(q, GIF_SET_TAG(1, 1, 0, 0, GIF_FLG_PACKED, 1), GIF_REG_AD);
  q++;

  PACK_GIFTAG(q, 1, GS_REG_TEXFLUSH);
  q++;

  return q;
}

// doesnt handle clut textures
qword_t* ClearTexture(qword_t* q, uint base, uint psm, uint w, uint h, uint r, uint g, uint b, uint a)
{
  constexpr uint PAGE_WIDTH = 64;

  const uint bw = w / PAGE_WIDTH;

  // 5 registers being set, 1 per nloop
  PACK_GIFTAG(q, GIF_SET_TAG(7, 0, 0, 0, 0, 1), GIF_REG_AD);
  q++;

  // setup to draw a sprite
  // no texture mapping, no shading, etc
  PACK_GIFTAG(q, GS_SET_PRIM(GS_PRIM_SPRITE, 0, GS_DISABLE, GS_DISABLE, GS_DISABLE, GS_DISABLE, 0, 0, 0), GS_REG_PRIM);
  q++;

  PACK_GIFTAG(q, GS_SET_PRMODECONT(1), GS_REG_PRMODECONT);
  q++;

  // setup color
  // clear left side of cache
  PACK_GIFTAG(q, GS_SET_FRAME(base / 2048, bw, psm, GS_DISABLE), GS_REG_FRAME);
  q++;

  // setup depth
  // clear right side of cache
  PACK_GIFTAG(q, GS_SET_ZBUF(base / 2048, psm, GS_DISABLE), GS_REG_ZBUF);
  q++;

  // set z and alpha to always pass
  PACK_GIFTAG(q, GS_SET_TEST(0, 1, 0, 0, 0, 0, 1, 1), GS_REG_TEST);
  q++;

  // clear value, q = 1.0f (not used)
  PACK_GIFTAG(q, GS_SET_RGBAQ(r, g, b, a, 0x3f800000), GS_REG_RGBAQ);
  q++;

  // scissor is texture dims
  PACK_GIFTAG(q, GS_SET_SCISSOR(0, w, 0, h), GS_REG_SCISSOR);
  q++;

  // pack rbga into z
  const uint z = r | g << 8 | b << 16 | a << 24;

  // upper left corner
  uint x0 = 0;
  uint y0 = 0;

  // bottom right corner
  uint x1 = PAGE_WIDTH / 2; // offset by half a page
  uint y1 = h;

  qword_t* tag = q;
  q++;

  // by page, draw a sprite half a page wide and texture height tall
  for (uint i = 0; i < bw; i++)
  {  
    q->dw[0] = GIF_SET_XYZ(x0 << 4, y0 << 4, z);
    q->dw[1] = GIF_SET_XYZ(x1 << 4, y1 << 4, z);

    // move to the right one page
    x0 += PAGE_WIDTH;
    x1 += PAGE_WIDTH;

    q++;
  }

  PACK_GIFTAG(tag, GIF_SET_TAG(q - tag - 1, 0, 0, 0, GIF_FLG_REGLIST, 2), DRAW_XYZ_REGLIST);

  return q;
}

qword_t* RenderTexturedSprite(qword_t* q, Texture* tex, uint x0, uint y0, uint x1, uint y1)
{
  const uint vram_ptr = tex->VramPtr();
  const uint clut_vram_ptr = tex->ClutVramPtr();

  const uint psm = tex->Psm();
  const uint clut_psm = tex->ClutPsm();

  const uint bw = tex->BufferWidth();
  const uint tw = tex->WidthLog2();
  const uint th = tex->HeightLog2();

  const uint u0 = 0;
  const uint v0 = 0;

  const uint u1 = tex->Width();
  const uint v1 = tex->Height();

  PACK_GIFTAG(q, GIF_SET_TAG(7, 0, 0, 0, 0, 1), GIF_REG_AD);
  q++;

  PACK_GIFTAG(q, GS_SET_PRIM(GS_PRIM_SPRITE, 0, GS_ENABLE, GS_DISABLE, GS_DISABLE, GS_DISABLE, 1, 0, 0), GS_REG_PRIM);
  q++;
  PACK_GIFTAG(q, GS_SET_TEX0(vram_ptr, bw, psm, tw, th, 0, 1, clut_vram_ptr, clut_psm, 0, 0, tex->IsPaletted()), GS_REG_TEX0);
  q++;

  PACK_GIFTAG(q, GS_SET_RGBAQ(0, 0, 0, 0x80, 0x3f800000), GS_REG_RGBAQ);
  q++;

  // v0
  PACK_GIFTAG(q, GS_SET_UV(u0 << 4, v0 << 4), GS_REG_UV);
  q++;
  PACK_GIFTAG(q, GS_SET_XYZ(x0 << 4, y0 << 4, 0xFFFFFFFFF), GS_REG_XYZ2);
  q++;

  // v1
  PACK_GIFTAG(q, GS_SET_UV(u1 << 4, v1 << 4), GS_REG_UV);
  q++;
  PACK_GIFTAG(q, GS_SET_XYZ(x1 << 4, y1 << 4, 0xFFFFFFFFF), GS_REG_XYZ2); // vertex kick (2 XYZ with sprite set)
  q++;

  return q;
}

int main(int argc, char* argv[])
{
  dma_channel_initialize(DMA_CHANNEL_GIF, NULL, 0);
  dma_channel_fast_waits(DMA_CHANNEL_GIF);

  const int color_target_address = graph_vram_allocate(FB_WIDTH, FB_HEIGHT, FB_CPSM, GRAPH_ALIGN_PAGE);
  const int depth_target_address = graph_vram_allocate(FB_WIDTH, FB_HEIGHT, FB_ZPSM, GRAPH_ALIGN_PAGE);

  // SMODE1 SMODE2 etc, disable their filtering
  graph_set_mode(GRAPH_MODE_INTERLACED, GRAPH_MODE_NTSC, GRAPH_MODE_FIELD, GRAPH_DISABLE);

  // DISPLAY1 + DISPLAY2, only care about DISPLAY1
  graph_set_screen(0, 0, FB_WIDTH, FB_HEIGHT);

  // BGCOLOR - red
  graph_set_bgcolor(0, 255, 0);

  // DISPFB0
  graph_set_framebuffer(0, color_target_address, FB_WIDTH, FB_CPSM, 0, 0);

  // PMODE: rc1 + fixed alpha + OUT1 alpha = rc1 alpha + bgcolor + 128 alpha
  graph_set_output(1, 0, 0, 0, 1, 0x80);

  packet_t* packet = packet_init(50000, PACKET_NORMAL);

  std::array<Texture, 13> textures = 
  {
    Texture{ 16, 16, GS_PSM_8H, GS_PSM_32 },
    Texture{ 16, 16, GS_PSM_4HL, GS_PSM_32 },
    Texture{ 16, 16, GS_PSM_32 },
    Texture{ 16, 16, GS_PSM_4HH, GS_PSM_32 },
    Texture{ 16, 16, GS_PSM_16 },
    Texture{ 16, 16, GS_PSM_24 },
    Texture{ 16, 16, GS_PSM_16S },
    Texture{ 16, 16, GS_PSMZ_32 },
    Texture{ 16, 16, GS_PSMZ_16 },
    Texture{ 16, 16, GS_PSMZ_24 },
    Texture{ 16, 16, GS_PSMZ_16S },
    Texture{ 16, 16, GS_PSM_8, GS_PSM_32 },
    Texture{ 16, 16, GS_PSM_4, GS_PSM_32 },
  };

  {
    qword_t* q = packet->data;

    for (size_t i = 0; i < textures.size(); ++i)
    {
      auto& t = textures[i];

      t.Generate();
      q = t.Upload(q);
    }

    dma_channel_send_chain(DMA_CHANNEL_GIF, packet->data, q - packet->data, 0, 0);
    dma_wait_fast();
  }

  while (true)
  {
    qword_t* q = packet->data;

    // fast clear for color
    q = ClearTexture(q, color_target_address, FB_CPSM, FB_WIDTH, FB_HEIGHT, 0, 0, 255, 0x80);

    // reset some stuff after the clear
    PACK_GIFTAG(q, GIF_SET_TAG(5, 0, 0, 0, 0, 1), GIF_REG_AD);
    q++;
    PACK_GIFTAG(q, GS_SET_PRMODECONT(1), GS_REG_PRMODECONT);
    q++;
    PACK_GIFTAG(q, GS_SET_FRAME(color_target_address / 2048, FB_WIDTH / 64, FB_CPSM, GS_DISABLE), GS_REG_FRAME);
    q++;
    PACK_GIFTAG(q, GS_SET_ZBUF(depth_target_address / 2048, FB_ZPSM, GS_DISABLE), GS_REG_ZBUF);
    q++;
    PACK_GIFTAG(q, GS_SET_TEST(0, 1, 0, 0, 0, 0, 1, 1), GS_REG_TEST);
    q++;
    PACK_GIFTAG(q, GS_SET_SCISSOR(0, FB_WIDTH, 0, FB_HEIGHT), GS_REG_SCISSOR);
    q++;

    uint xoff = 0;
    uint yoff = 0;

    for (size_t i = 0; i < textures.size(); ++i)
    {
      const uint x0 = xoff;
      const uint y0 = yoff;
      const uint x1 = x0 + 128;
      const uint y1 = y0 + 128;

      q = RenderTexturedSprite(q, &textures[i], x0, y0, x1, y1);

      xoff += 128;

      if (xoff >= FB_WIDTH)
      {
        xoff = 0;
        yoff += 128;
      }
    }

    dma_channel_send_normal(DMA_CHANNEL_GIF, packet->data, q - packet->data, 0, 0);

    // no double buffer, just wait the dma
    dma_wait_fast();
    graph_wait_vsync();
  }

  free(packet);

  return EXIT_SUCCESS;
}