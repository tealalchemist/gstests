#pragma once

#include <gs_psm.h>
#include <gs_gp.h> // GS_SET_*
#include <gs_privileged.h> // GS_SET* for priv reg

#include "common/types.h"

qword* InterweaveClear(qword* q, uint base, uint psm, uint w, uint h, uint r, uint g, uint b, uint a);
qword* CopyVram(qword* q, uint dbp, uint dbw, uint dpsm, uint sbp, uint sbw, uint spsm, uint dx, uint dy, uint sx, uint sy, uint w, uint h);
