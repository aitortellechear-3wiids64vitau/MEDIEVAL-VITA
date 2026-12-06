#pragma once
#include "ui_font.hpp"
#include "world.hpp"
#include "models.hpp"

// Crisp 26x26 pixel-art medieval icons for every catalog tool & HUD action
inline void drawToolIcon(uint32_t* fb, int x, int y, ToolId tid, uint8_t playerColorIdx) {
  ColorRGB bc = getPlayerBannerColor(playerColorIdx);
  uint32_t pCol   = rgba(bc.r, bc.g, bc.b);
  uint32_t stone  = rgba(178, 182, 190);
  uint32_t stoneD = rgba(114, 118, 126);
  uint32_t wood   = rgba(138, 92, 48);
  uint32_t woodD  = rgba(84, 52, 26);
  uint32_t cream  = rgba(232, 216, 184);
  uint32_t gold   = rgba(242, 200, 74);
  uint32_t leaf   = rgba(78, 158, 58);
  uint32_t leafD  = rgba(46, 106, 42);
  uint32_t water  = rgba(52, 138, 214);
  uint32_t waterL = rgba(132, 206, 248);

  switch (tid) {
    case TOOL_GRASS:
      drawRect(fb, x + 2, y + 14, 22, 10, leaf);
      drawRect(fb, x + 4, y + 8, 3, 7, rgba(112, 192, 74));
      drawRect(fb, x + 11, y + 5, 3, 10, rgba(128, 206, 82));
      drawRect(fb, x + 18, y + 7, 3, 8, rgba(102, 182, 68));
      break;
    case TOOL_DIRT:
      drawRect(fb, x + 2, y + 12, 22, 12, rgba(146, 104, 62));
      drawRect(fb, x + 5, y + 15, 5, 4, rgba(174, 132, 84));
      drawRect(fb, x + 15, y + 14, 6, 4, rgba(120, 82, 44));
      break;
    case TOOL_COBBLE:
      drawRect(fb, x + 2, y + 10, 22, 14, stoneD);
      drawRect(fb, x + 3, y + 11, 9, 5, stone);
      drawRect(fb, x + 14, y + 11, 9, 5, stone);
      drawRect(fb, x + 7, y + 18, 10, 5, stone);
      break;
    case TOOL_SAND:
      drawRect(fb, x + 2, y + 14, 22, 10, rgba(224, 194, 126));
      drawRect(fb, x + 5, y + 11, 14, 4, rgba(240, 214, 148));
      break;
    case TOOL_SNOW:
      drawRect(fb, x + 2, y + 15, 22, 9, rgba(182, 204, 224));
      drawRect(fb, x + 6, y + 9, 14, 7, rgba(232, 244, 255));
      drawRect(fb, x + 10, y + 5, 6, 5, rgba(250, 252, 255));
      break;
    case TOOL_WATER:
      drawRect(fb, x + 2, y + 10, 22, 14, water);
      drawRect(fb, x + 4, y + 12, 7, 3, waterL);
      drawRect(fb, x + 14, y + 17, 7, 3, waterL);
      break;
    case TOOL_ELEV_UP:
      drawRect(fb, x + 3, y + 16, 20, 8, leafD);
      drawRect(fb, x + 6, y + 11, 14, 6, leaf);
      drawRect(fb, x + 11, y + 3, 4, 11, gold);
      drawRect(fb, x + 8, y + 6, 10, 3, gold);
      break;
    case TOOL_ELEV_DOWN:
      drawRect(fb, x + 3, y + 18, 20, 6, rgba(120, 86, 52));
      drawRect(fb, x + 11, y + 3, 4, 12, rgba(236, 118, 86));
      drawRect(fb, x + 8, y + 11, 10, 3, rgba(236, 118, 86));
      break;

    case TOOL_TOWN_CENTER:
      drawRect(fb, x + 2, y + 13, 14, 11, cream);
      drawRect(fb, x + 1, y + 8, 16, 5, pCol);
      drawRect(fb, x + 16, y + 7, 7, 17, stone);
      drawRect(fb, x + 15, y + 3, 9, 4, pCol);
      drawRect(fb, x + 7, y + 17, 4, 7, woodD);
      break;
    case TOOL_HOUSE_A:
      drawRect(fb, x + 4, y + 13, 18, 11, cream);
      drawRect(fb, x + 2, y + 8, 22, 5, pCol);
      drawRect(fb, x + 6, y + 5, 14, 4, pCol);
      drawRect(fb, x + 11, y + 17, 4, 7, woodD);
      break;
    case TOOL_HOUSE_B:
      drawRect(fb, x + 2, y + 10, 13, 14, cream);
      drawRect(fb, x + 1, y + 6, 15, 4, rgba(54, 102, 176));
      drawRect(fb, x + 15, y + 14, 9, 10, cream);
      drawRect(fb, x + 14, y + 10, 11, 4, pCol);
      break;
    case TOOL_MILL:
      drawRect(fb, x + 8, y + 10, 10, 14, cream);
      drawRect(fb, x + 7, y + 6, 12, 4, pCol);
      drawLine2D(fb, x + 4, y + 3, x + 22, y + 21, gold);
      drawLine2D(fb, x + 22, y + 3, x + 4, y + 21, gold);
      drawRect(fb, x + 11, y + 10, 4, 4, woodD);
      break;
    case TOOL_MARKET:
      drawRect(fb, x + 3, y + 13, 20, 11, wood);
      drawRect(fb, x + 2, y + 7, 22, 6, pCol);
      drawRect(fb, x + 6, y + 7, 4, 6, cream);
      drawRect(fb, x + 14, y + 7, 4, 6, cream);
      break;
    case TOOL_BLACKSMITH:
      drawRect(fb, x + 3, y + 14, 14, 10, woodD);
      drawRect(fb, x + 17, y + 5, 6, 19, stoneD);
      drawRect(fb, x + 18, y + 2, 4, 3, rgba(246, 126, 38));
      drawRect(fb, x + 5, y + 17, 9, 4, stone);
      break;
    case TOOL_CATHEDRAL:
      drawRect(fb, x + 3, y + 8, 5, 16, stone);
      drawRect(fb, x + 18, y + 8, 5, 16, stone);
      drawRect(fb, x + 4, y + 3, 3, 5, gold);
      drawRect(fb, x + 19, y + 3, 3, 5, gold);
      drawRect(fb, x + 8, y + 13, 10, 11, cream);
      drawRect(fb, x + 8, y + 10, 10, 3, rgba(54, 102, 176));
      break;
    case TOOL_FOUNTAIN:
      drawRect(fb, x + 3, y + 17, 20, 7, stone);
      drawRect(fb, x + 5, y + 16, 16, 3, water);
      drawRect(fb, x + 11, y + 9, 4, 8, stoneD);
      drawRect(fb, x + 9, y + 4, 8, 4, waterL);
      break;

    case TOOL_WALL:
      drawRect(fb, x + 2, y + 10, 22, 14, stone);
      drawRect(fb, x + 2, y + 6, 5, 4, stone);
      drawRect(fb, x + 10, y + 6, 6, 4, stone);
      drawRect(fb, x + 19, y + 6, 5, 4, stone);
      break;
    case TOOL_GATE:
      drawRect(fb, x + 2, y + 7, 7, 17, stone);
      drawRect(fb, x + 17, y + 7, 7, 17, stone);
      drawRect(fb, x + 2, y + 7, 22, 6, stoneD);
      drawRect(fb, x + 10, y + 14, 6, 10, rgba(32, 22, 14));
      break;
    case TOOL_TOWER:
      drawRect(fb, x + 7, y + 9, 12, 15, stone);
      drawRect(fb, x + 6, y + 4, 14, 5, pCol);
      drawRect(fb, x + 11, y + 1, 4, 3, gold);
      break;
    case TOOL_CASTLE:
      drawRect(fb, x + 2, y + 10, 6, 14, stoneD);
      drawRect(fb, x + 18, y + 10, 6, 14, stoneD);
      drawRect(fb, x + 7, y + 7, 12, 17, stone);
      drawRect(fb, x + 9, y + 3, 8, 4, pCol);
      drawRect(fb, x + 10, y + 16, 6, 8, woodD);
      break;
    case TOOL_BRIDGE:
      drawRect(fb, x + 1, y + 18, 24, 6, water);
      drawRect(fb, x + 2, y + 12, 22, 5, wood);
      drawRect(fb, x + 4, y + 8, 3, 5, woodD);
      drawRect(fb, x + 19, y + 8, 3, 5, woodD);
      drawRect(fb, x + 4, y + 8, 18, 2, wood);
      break;

    case TOOL_PINE:
      drawRect(fb, x + 11, y + 18, 4, 6, woodD);
      drawRect(fb, x + 5, y + 13, 16, 5, leafD);
      drawRect(fb, x + 7, y + 8, 12, 5, leaf);
      drawRect(fb, x + 10, y + 3, 6, 5, rgba(96, 172, 74));
      break;
    case TOOL_OAK:
      drawRect(fb, x + 11, y + 16, 4, 8, woodD);
      drawCircle2D(fb, x + 13, y + 10, 8, leaf);
      drawCircle2D(fb, x + 11, y + 8, 5, rgba(102, 178, 72));
      break;
    case TOOL_PALM:
      drawRect(fb, x + 11, y + 10, 4, 14, wood);
      drawRect(fb, x + 3, y + 6, 9, 4, leaf);
      drawRect(fb, x + 14, y + 6, 9, 4, leaf);
      drawRect(fb, x + 8, y + 3, 10, 4, rgba(112, 194, 72));
      break;
    case TOOL_ROCKS:
      drawRect(fb, x + 4, y + 13, 12, 11, stoneD);
      drawRect(fb, x + 12, y + 16, 10, 8, stone);
      drawRect(fb, x + 7, y + 10, 6, 4, stone);
      break;
    case TOOL_ORCHARD:
      drawRect(fb, x + 2, y + 12, 22, 12, woodD);
      drawRect(fb, x + 4, y + 9, 4, 10, gold);
      drawRect(fb, x + 11, y + 9, 4, 10, gold);
      drawRect(fb, x + 18, y + 9, 4, 10, gold);
      break;
    case TOOL_BANNER:
      drawRect(fb, x + 6, y + 3, 3, 21, gold);
      drawRect(fb, x + 9, y + 4, 13, 9, pCol);
      drawRect(fb, x + 12, y + 6, 5, 5, gold);
      break;
    default: break;
  }
}

inline void drawCrownIcon(uint32_t* fb, int x, int y, uint32_t goldCol, uint32_t gemCol) {
  drawRect(fb, x + 2, y + 13, 16, 5, goldCol);
  drawRect(fb, x + 2, y + 5, 3, 9, goldCol);
  drawRect(fb, x + 8, y + 3, 4, 11, goldCol);
  drawRect(fb, x + 15, y + 5, 3, 9, goldCol);
  drawRect(fb, x + 9, y + 14, 2, 3, gemCol);
}

inline void drawDemolishIcon(uint32_t* fb, int x, int y, uint32_t col) {
  drawLine2D(fb, x + 3, y + 15, x + 14, y + 4, rgba(196, 146, 84));
  drawLine2D(fb, x + 4, y + 15, x + 15, y + 4, rgba(196, 146, 84));
  drawRect(fb, x + 11, y + 2, 7, 5, col);
}
