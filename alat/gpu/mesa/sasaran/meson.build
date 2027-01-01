# yslumd.dll (driver Direct3D untuk yslgpu.sys) dan yslumd_uji.dll (sama, ditambah kernel tiruan supaya bisa dimuat sebagai "software driver" di PC mana pun). SPDX-License-Identifier: MIT
_ysl_inc = [inc_include, inc_src, inc_gallium, inc_gallium_aux, inc_d3d10umd, inc_gallium_winsys, inc_gallium_winsys_sw, inc_gallium_drivers, inc_winddk, inc_freedreno, include_directories('../../../freedreno/drm/ysl')]
_ysl_dep = [dep_ws2_32, idep_nir, driver_swrast, driver_freedreno, idep_mesautil]
yslumd = shared_library('yslumd', ['ysl_umd.c'], vs_module_defs : host_machine.cpu_family() == 'x86' ? 'yslumd_x86.def' : 'yslumd.def', include_directories : _ysl_inc, link_whole : [libd3d10umd], link_with : [libgallium], dependencies : _ysl_dep, name_prefix : '', install : true)
if host_machine.cpu_family() != 'x86'
  yslumd_uji = shared_library('yslumd_uji', ['ysl_umd.c', 'ysl_d3dkmt.c'], vs_module_defs : 'yslumd_uji.def', include_directories : _ysl_inc, link_whole : [libd3d10umd], link_with : [libgallium], dependencies : _ysl_dep, name_prefix : '', install : false)
endif
