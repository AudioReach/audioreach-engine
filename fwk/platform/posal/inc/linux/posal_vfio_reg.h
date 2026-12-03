/**
 * \file posal_vfio_reg.h
 * \brief
 *       This file reads the VFIO device base physical address from the device-tree reg property.
 *
 * \copyright
 *  Copyright (c) Qualcomm Technologies, Inc. and/or its subsidiaries.
 *  SPDX-License-Identifier: BSD-3-Clause
 */

#ifndef POSAL_VFIO_REG_H
#define POSAL_VFIO_REG_H

#include <stdint.h>
#include <stdio.h>

/* Reads the base PA from <dev_dir>/of_node/reg. The cell count comes from <dev_dir>/of_node/../#address-cells
 * (1 or 2 cells, big-endian 32-bit). Returns 0 on success, -1 on any read or format error. */
static inline int posal_vfio_reg_read_base(const char *dev_dir, uint64_t *base_pa)
{
   unsigned char buf[16];
   char path[256];
   uint64_t base = 0;
   FILE *f;
   size_t n, i;
   unsigned int cells;

   snprintf(path, sizeof(path), "%s/of_node/../#address-cells", dev_dir);
   f = fopen(path, "rb");
   if (!f)
      return -1;
   n = fread(buf, 1, 4, f);
   fclose(f);
   if (n != 4)
      return -1;
   cells = ((unsigned int)buf[0] << 24) | ((unsigned int)buf[1] << 16) | ((unsigned int)buf[2] << 8) | buf[3];
   if (cells != 1 && cells != 2)
      return -1;

   snprintf(path, sizeof(path), "%s/of_node/reg", dev_dir);
   f = fopen(path, "rb");
   if (!f)
      return -1;
   n = fread(buf, 1, sizeof(buf), f);
   fclose(f);
   if (n < 4 * cells)
      return -1;

   for (i = 0; i < cells; i++) {
      uint32_t cell = ((uint32_t)buf[4 * i] << 24) | ((uint32_t)buf[4 * i + 1] << 16) |
                      ((uint32_t)buf[4 * i + 2] << 8) | buf[4 * i + 3];
      base = (base << 32) | cell;
   }

   *base_pa = base;
   return 0;
}

#endif /* POSAL_VFIO_REG_H */
