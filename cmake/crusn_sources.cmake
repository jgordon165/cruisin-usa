# The translated game and the portable machine it runs on: everything but a host's own services
# (src/platform/<host>) and the SDL-specific input. Shared by the desktop and web builds (CMakeLists.txt),
# the core probes, and the Xbox 360 build (src/platform/xbox360/CMakeLists.txt). Paths are relative to the
# repository root.
set(CRUSN_CORE_SOURCES
  src/portable/rom.c
  src/portable/output.c
  src/portable/machine.c
  src/portable/memory.c
  src/portable/romreader.c
  src/portable/trace.c
  src/portable/validator.c
  src/game/attrdrne.c
  src/game/attracta.c
  src/game/audits.c
  src/game/backgrnd.c
  src/game/bonus.c
  src/game/bssstart.c
  src/portable/c3x_float.c
  src/portable/dcs_board.cpp
  src/portable/display_list.c
  src/game/chopper.c
  src/game/cksum.c
  src/game/cmos.c
  src/game/cointab.c
  src/game/colla.c
  src/game/coin.c
  src/game/commdrne.c
  src/game/commq.c
  src/game/comm.c
  src/game/comp.c
  src/game/cornobj.c
  src/game/cusa.c
  src/game/date.c
  src/game/delta.c
  src/game/diag.c
  src/game/dirq.c
  src/game/drones.c
  src/game/effects.c
  src/game/error.c
  src/game/flame.c
  src/game/font1a.c
  src/game/font.c
  src/game/galil.c
  src/game/heads.c
  src/game/hottub.c
  src/game/hpmath.c
  src/game/hstdp.c
  src/game/hud.c
  src/game/infin.c
  src/game/intro.c
  src/game/invtab30.c
  src/game/leg.c
  src/game/line.c
  src/game/map.c
  src/game/math_cusa.c
  src/game/memtest.c
  src/game/motion.c
  src/game/mproc.c
  src/game/obj.c
  src/game/objects.c
  src/game/overlay.c
  src/game/pall.c
  src/game/plyr.c
  src/game/racer.c
  src/game/rho.c
  src/game/routs.c
  src/game/rroad.c
  src/game/roadblck.c
  src/game/roadkill.c
  src/game/setups.c
  src/game/sigma.c
  src/game/smoke.c
  src/game/sndtaba.c
  src/game/snd.c
  src/game/texttab.c
  src/game/text.c
  src/game/totala.c
  src/game/tracksel.c
  src/game/trans.c
  src/game/util.c
  src/game/wave.c
  src/game/wheel.c
)

# The adsp2100 interpreter (DCS sound board) needs the target's byte order (lib/adsp2100/adsp2100types.h).
function(crusn_adsp2100_byte_order target)
  if(CMAKE_CXX_BYTE_ORDER STREQUAL "BIG_ENDIAN")
    target_compile_definitions(${target} PRIVATE MSB_FIRST)
  else()
    target_compile_definitions(${target} PRIVATE LSB_FIRST)
  endif()
endfunction()
