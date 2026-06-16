#include <dma.h>
#include <dma_tags.h>
#include <gif_tags.h>
#include <packet.h>

#include <graph.h>
#include <draw.h>

#include "common/gs.h"

qword_t* InterweaveClear(qword_t* q, uint base, uint psm, uint w, uint h, uint r, uint g, uint b, uint a)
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

qword* CopyVram(qword* q, uint dbp, uint dbw, uint dpsm, uint sbp, uint sbw, uint spsm, uint dx, uint dy, uint sx, uint sy, uint w, uint h)
{
  PACK_GIFTAG(q, GIF_SET_TAG(4, 0, 0, 0, 0, 1), GIF_REG_AD);
  q++;

  PACK_GIFTAG(q, GS_SET_BITBLTBUF(sbp / 64, sbw / 64, spsm, dbp / 64, dbw / 64, dpsm), GS_REG_BITBLTBUF);
  q++;

  PACK_GIFTAG(q, GS_SET_TRXPOS(sx, sy, dx, dy, 0), GS_REG_TRXDIR);
  q++;

  PACK_GIFTAG(q, GS_SET_TRXREG(w, h), GS_REG_TRXREG);
  q++;

  PACK_GIFTAG(q, GS_SET_TRXDIR(2), GS_REG_TRXDIR);
  q++;

  return q;
}
