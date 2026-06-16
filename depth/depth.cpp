#include <stdlib.h>
#include <stdio.h>

#include <kernel.h>
#include <malloc.h>
#include <graph.h>
#include <dma.h>
#include <dma_tags.h>
#include <gif_tags.h>
#include <packet.h>

#include "common/types.h"
#include "common/gs.h"

constexpr uint FB_WIDTH = 640;
constexpr uint FB_HEIGHT = 448;

constexpr uint FB_CPSM = GS_PSM_24;
constexpr uint FB_ZPSM = GS_PSMZ_24;

int main(int argc, char* argv[])
{
  dma_channel_initialize(DMA_CHANNEL_GIF, NULL, 0);
  dma_channel_fast_waits(DMA_CHANNEL_GIF);

  const int color_target_address = graph_vram_allocate(FB_WIDTH, FB_HEIGHT, FB_CPSM, GRAPH_ALIGN_PAGE);
  const int depth_target_address = graph_vram_allocate(FB_WIDTH, FB_HEIGHT, FB_ZPSM, GRAPH_ALIGN_PAGE);

  graph_set_mode(GRAPH_MODE_INTERLACED, GRAPH_MODE_NTSC, GRAPH_MODE_FIELD, GRAPH_DISABLE);
  graph_set_screen(0, 0, FB_WIDTH, FB_HEIGHT);
  graph_set_bgcolor(255, 0, 255);
  graph_set_framebuffer(0, color_target_address, FB_WIDTH, FB_CPSM, 0, 0);
  graph_set_output(1, 0, 1, 0, 1, 0xFF);

  packet_t* packet = packet_init(50000, PACKET_NORMAL);
  while (true)
  {
    qword* q = packet->data;

    q = InterweaveClear(q, depth_target_address, FB_CPSM, FB_WIDTH, FB_HEIGHT, 0, 0, 0, 0);

    // draw reset
    {
      PACK_GIFTAG(q, GIF_SET_TAG(5, 0, 0, 0, 0, 1), GIF_REG_AD);
      q++;

      PACK_GIFTAG(q, GS_SET_PRMODECONT(1), GS_REG_PRMODECONT);
      q++;

      PACK_GIFTAG(q, GS_SET_FRAME(color_target_address / 2048, FB_WIDTH / 64, FB_CPSM, GS_DISABLE), GS_REG_FRAME);
      q++;

      PACK_GIFTAG(q, GS_SET_ZBUF(depth_target_address / 2048, FB_ZPSM, GS_DISABLE), GS_REG_ZBUF);
      q++;

      PACK_GIFTAG(q, GS_SET_TEST(0, 0, 0, 0, 0, 0, 1, 2), GS_REG_TEST);
      q++;

      PACK_GIFTAG(q, GS_SET_SCISSOR(0, FB_WIDTH, 0, FB_HEIGHT), GS_REG_SCISSOR);
      q++;
    }

    // traingle 1
    {
      PACK_GIFTAG(q, GIF_SET_TAG(7, 0, 0, 0, 0, 1), GIF_REG_AD);
      q++;

      PACK_GIFTAG(q, GS_SET_PRIM(GS_PRIM_TRIANGLE, 1, GS_DISABLE, GS_DISABLE, GS_DISABLE, GS_DISABLE, 1, 0, 0), GS_REG_PRIM);
      q++;

      // bottom left
      PACK_GIFTAG(q, GS_SET_RGBAQ(255, 0, 0, 0x80, 0x3f800000), GS_REG_RGBAQ);
      q++;

      PACK_GIFTAG(q, GS_SET_XYZ(0 << 4, FB_HEIGHT << 4, 0x0), GS_REG_XYZ2);
      q++;

      // bottom right
      PACK_GIFTAG(q, GS_SET_RGBAQ(0, 255, 0, 0x80, 0x3f800000), GS_REG_RGBAQ);
      q++;

      PACK_GIFTAG(q, GS_SET_XYZ(FB_WIDTH << 4, FB_HEIGHT << 4, 0x0), GS_REG_XYZ2);
      q++;

      // top
      PACK_GIFTAG(q, GS_SET_RGBAQ(0, 0, 255, 0x80, 0x3f800000), GS_REG_RGBAQ);
      q++;

      PACK_GIFTAG(q, GS_SET_XYZ((FB_WIDTH / 2) << 4, 0 << 4, 0xFF), GS_REG_XYZ2);
      q++;
    }

    // traingle 2
    {
      PACK_GIFTAG(q, GIF_SET_TAG(7, 0, 0, 0, 0, 1), GIF_REG_AD);
      q++;

      PACK_GIFTAG(q, GS_SET_PRIM(GS_PRIM_TRIANGLE, 1, GS_DISABLE, GS_DISABLE, GS_DISABLE, GS_DISABLE, 1, 0, 0), GS_REG_PRIM);
      q++;

      // bottom
      PACK_GIFTAG(q, GS_SET_RGBAQ(0, 0, 0, 0x80, 0x3f800000), GS_REG_RGBAQ);
      q++;

      PACK_GIFTAG(q, GS_SET_XYZ((FB_WIDTH / 2) << 4, FB_HEIGHT << 4, 0xFF8), GS_REG_XYZ2);
      q++;

      // top right
      PACK_GIFTAG(q, GS_SET_RGBAQ(0, 255, 0, 0x80, 0x3f800000), GS_REG_RGBAQ);
      q++;

      PACK_GIFTAG(q, GS_SET_XYZ(FB_WIDTH << 4, 0 << 4, 0x0), GS_REG_XYZ2);
      q++;

      // top left
      PACK_GIFTAG(q, GS_SET_RGBAQ(255, 0, 0, 0x80, 0x3f800000), GS_REG_RGBAQ);
      q++;

      PACK_GIFTAG(q, GS_SET_XYZ(0 << 4, 0 << 4, 0x0), GS_REG_XYZ2);
      q++;
    }

    q = CopyVram(q, color_target_address, FB_WIDTH, FB_CPSM, depth_target_address, FB_WIDTH, FB_ZPSM, 0, 0, 0, 0, FB_WIDTH, FB_HEIGHT);

    dma_channel_send_normal(DMA_CHANNEL_GIF, packet->data, q - packet->data, 0, 0);
    dma_wait_fast();
    graph_wait_vsync();
  }

  free(packet);

  return EXIT_SUCCESS;
}