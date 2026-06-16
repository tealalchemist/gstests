#pragma once

#include "common/types.h"

class Texture
{
public:
  Texture() = delete;
  Texture(uint width, uint height, uint psm, uint cpsm = GS_PSM_32);
  ~Texture();

public:
  uint Width() const;
  uint WidthLog2() const;
  uint Height() const;
  uint HeightLog2() const;
  uint Psm() const;
  uint ByteCount() const;
  uint QuadWordCount() const;
  uint Bpp() const;
  uint VramPtr() const;
  uint BufferWidth() const;
  u8* Data();

  // 4 and 8 bit textures
  bool IsPaletted() const;
  uint ClutWidth() const;
  uint ClutHeight() const;
  uint ClutPsm() const;
  uint ClutByteCount() const;
  uint ClutQuadWordCount() const;
  uint ClutBpp() const;
  uint ClutVramPtr() const;
  u8* ClutData() const;

public:
  void Init();
  void Generate();
  qword_t* Upload(qword_t* q);

private:
  uint m_width{ 0 };
  uint m_height{ 0 };

  uint m_psm{ GS_PSM_32 };
  uint m_clut_psm{ GS_PSM_32 };

  u8* m_ptr{ nullptr };
  u8* m_clut_ptr{ nullptr };

  uint m_vram_ptr{ 0 };
  uint m_clut_vram_ptr{ 0 };
};