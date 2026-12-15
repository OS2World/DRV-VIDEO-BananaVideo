# Banana Video - Open Watcom 2, run on ArcaOS:  build.cmd   (or: wmake)
# Compiler flags and DLL segment attributes are the ones of the OpenGRADD sample that ran on the
# target machine; do not change them without testing there.

DFLAGS = -i=src\include -i=$(%WATCOM)\h -i=$(%WATCOM)\h\os2 -bt=os2 -bd -zq -s -os -w3
EFLAGS = -i=src\include -i=$(%WATCOM)\h -i=$(%WATCOM)\h\os2 -bt=os2 -zq -w3
ATTR = segment type data shared resident preload segment type code shared resident preload

COREL = bin\d\bv_entry.obj,bin\d\bv_core.obj,bin\d\bv_proc.obj,bin\d\bv_vman.obj,bin\d\bv_pci.obj,bin\d\bv_names.obj,bin\d\bdm_fb.obj,bin\d\bv_fbconf.obj,bin\d\bdm_gen9.obj,bin\d\bv_gen9.obj,bin\d\bv_shadow.obj,bin\d\bv_sync.obj
CORE = bin\d\bv_entry.obj bin\d\bv_core.obj bin\d\bv_proc.obj bin\d\bv_vman.obj bin\d\bv_pci.obj bin\d\bv_names.obj bin\d\bdm_fb.obj bin\d\bv_fbconf.obj bin\d\bdm_gen9.obj bin\d\bv_gen9.obj bin\d\bv_shadow.obj bin\d\bv_sync.obj
HDRS = src\include\bv.h src\include\bv_vman.h src\include\bv_fbconf.h src\include\bv_gen9.h src\include\bv_shadow.h src\include\bv_hwptr.h src\include\bv_shape.h src\include\bv_bright.h src\include\bv_scale.h

all: bin\bananagd.dll bin\bananahw.dll bin\bananafl.dll bin\bvtest.exe bin\bvprobe.exe bin\bvbench.exe bin\bvbright.exe bin\bvauto.exe .SYMBOLIC

bin\d\bv_entry.obj: src\gradd\bv_entry.c $(HDRS)
	wcc386 $(DFLAGS) -fo=$@ src\gradd\bv_entry.c
bin\d\bv_core.obj: src\gradd\bv_core.c $(HDRS)
	wcc386 $(DFLAGS) -fo=$@ src\gradd\bv_core.c
bin\d\bv_proc.obj: src\gradd\bv_proc.c $(HDRS)
	wcc386 $(DFLAGS) -fo=$@ src\gradd\bv_proc.c
bin\d\bv_vman.obj: src\gradd\bv_vman.c $(HDRS)
	wcc386 $(DFLAGS) -fo=$@ src\gradd\bv_vman.c
bin\d\bv_pci.obj: src\gradd\bv_pci.c $(HDRS)
	wcc386 $(DFLAGS) -fo=$@ src\gradd\bv_pci.c
bin\d\bv_names.obj: src\gradd\bv_names.c $(HDRS)
	wcc386 $(DFLAGS) -fo=$@ src\gradd\bv_names.c
bin\d\bdm_fb.obj: src\bdm\bdm_fb.c $(HDRS)
	wcc386 $(DFLAGS) -fo=$@ src\bdm\bdm_fb.c
bin\d\bv_fbconf.obj: src\bdm\bv_fbconf.c $(HDRS)
	wcc386 $(DFLAGS) -fo=$@ src\bdm\bv_fbconf.c
bin\d\bdm_gen9.obj: src\bdm\bdm_gen9.c $(HDRS)
	wcc386 $(DFLAGS) -fo=$@ src\bdm\bdm_gen9.c
bin\d\bv_gen9.obj: src\bdm\bv_gen9.c $(HDRS)
	wcc386 $(DFLAGS) -fo=$@ src\bdm\bv_gen9.c
bin\d\bdm_select.obj: src\bdm\bdm_select.c $(HDRS)
	wcc386 $(DFLAGS) -fo=$@ src\bdm\bdm_select.c
bin\d\select_fail.obj: src\bdm\bdm_select.c $(HDRS)
	wcc386 $(DFLAGS) -dBV_ALWAYS_FAIL -fo=$@ src\bdm\bdm_select.c

bin\d\bv_shadow.obj: src\gradd\bv_shadow.c $(HDRS)
	wcc386 $(DFLAGS) -fo=$@ src\gradd\bv_shadow.c
bin\d\bv_sync.obj: src\gradd\bv_sync.c $(HDRS)
	wcc386 $(DFLAGS) -ot -ox -fo=$@ src\gradd\bv_sync.c
bin\e\bv_sync.obj: src\gradd\bv_sync.c $(HDRS)
	wcc386 $(EFLAGS) -fo=$@ src\gradd\bv_sync.c

# the driver, and a twin whose INIT always fails (test aid)
bin\bananagd.dll: $(CORE) bin\d\bdm_select.obj
	wlink system os2v2_dll $(ATTR) name $@ file $(COREL),bin\d\bdm_select.obj option quiet,map=bin\bananagd.map library os2386 export HWEntry.1 resident
bin\bananafl.dll: $(CORE) bin\d\select_fail.obj
	wlink system os2v2_dll $(ATTR) name $@ file $(COREL),bin\d\select_fail.obj option quiet,map=bin\bananafl.map library os2386 export HWEntry.1 resident

# experimental twin with the hardware pointer (module name must equal the file name)
bin\d\core_hw.obj: src\gradd\bv_core.c $(HDRS)
	wcc386 $(DFLAGS) -dBV_HWPTR -fo=$@ src\gradd\bv_core.c
bin\d\bv_shape.obj: src\gradd\bv_shape.c $(HDRS)
	wcc386 $(DFLAGS) -fo=$@ src\gradd\bv_shape.c
bin\e\bv_shape.obj: src\gradd\bv_shape.c $(HDRS)
	wcc386 $(EFLAGS) -fo=$@ src\gradd\bv_shape.c
bin\d\bv_hwptr.obj: src\gradd\bv_hwptr.c $(HDRS)
	wcc386 $(DFLAGS) -fo=$@ src\gradd\bv_hwptr.c
bin\d\bv_bright.obj: src\gradd\bv_bright.c $(HDRS)
	wcc386 $(DFLAGS) -fo=$@ src\gradd\bv_bright.c
bin\d\bv_scale.obj: src\gradd\bv_scale.c $(HDRS)
	wcc386 $(DFLAGS) -fo=$@ src\gradd\bv_scale.c
bin\d\bv_fit.obj: src\gradd\bv_fit.c $(HDRS)
	wcc386 $(DFLAGS) -fo=$@ src\gradd\bv_fit.c
bin\e\bv_fit.obj: src\gradd\bv_fit.c $(HDRS)
	wcc386 $(EFLAGS) -fo=$@ src\gradd\bv_fit.c
HWL = bin\d\bv_entry.obj,bin\d\core_hw.obj,bin\d\bv_proc.obj,bin\d\bv_vman.obj,bin\d\bv_pci.obj,bin\d\bv_names.obj,bin\d\bdm_fb.obj,bin\d\bv_fbconf.obj,bin\d\bdm_gen9.obj,bin\d\bv_gen9.obj,bin\d\bv_shadow.obj,bin\d\bv_sync.obj,bin\d\bdm_select.obj,bin\d\bv_hwptr.obj,bin\d\bv_shape.obj,bin\d\bv_bright.obj,bin\d\bv_scale.obj,bin\d\bv_fit.obj
bin\bananahw.dll: $(CORE) bin\d\core_hw.obj bin\d\bv_hwptr.obj bin\d\bv_bright.obj bin\d\bv_scale.obj bin\d\bv_fit.obj bin\d\bv_shape.obj bin\d\bdm_select.obj
	wlink system os2v2_dll $(ATTR) name $@ file $(HWL) option quiet,map=bin\bananahw.map library os2386 export HWEntry.1 resident export BananaDpms.2 resident

bin\e\bv_vman.obj: src\gradd\bv_vman.c $(HDRS)
	wcc386 $(EFLAGS) -fo=$@ src\gradd\bv_vman.c
bin\e\bv_pci.obj: src\gradd\bv_pci.c $(HDRS)
	wcc386 $(EFLAGS) -fo=$@ src\gradd\bv_pci.c
bin\e\bv_fbconf.obj: src\bdm\bv_fbconf.c $(HDRS)
	wcc386 $(EFLAGS) -fo=$@ src\bdm\bv_fbconf.c
bin\e\bv_gen9.obj: src\bdm\bv_gen9.c $(HDRS)
	wcc386 $(EFLAGS) -fo=$@ src\bdm\bv_gen9.c
bin\e\bdm_gen9.obj: src\bdm\bdm_gen9.c $(HDRS)
	wcc386 $(EFLAGS) -fo=$@ src\bdm\bdm_gen9.c
bin\e\bvtest.obj: test\bvtest.c $(HDRS)
	wcc386 $(EFLAGS) -fo=$@ test\bvtest.c
bin\e\bvprobe.obj: tools\bvprobe.c $(HDRS)
	wcc386 $(EFLAGS) -fo=$@ tools\bvprobe.c

bin\bvtest.exe: bin\e\bv_fit.obj bin\e\bv_shape.obj bin\e\bv_sync.obj bin\e\bvtest.obj bin\e\bv_vman.obj bin\e\bv_pci.obj bin\e\bv_fbconf.obj bin\e\bv_gen9.obj
	wlink system os2v2 name $@ file bin\e\bv_fit.obj,bin\e\bv_shape.obj,bin\e\bv_sync.obj,bin\e\bvtest.obj,bin\e\bv_vman.obj,bin\e\bv_pci.obj,bin\e\bv_fbconf.obj,bin\e\bv_gen9.obj option quiet
bin\bvprobe.exe: bin\e\bvprobe.obj bin\e\bdm_gen9.obj bin\e\bv_gen9.obj bin\e\bv_vman.obj bin\e\bv_pci.obj
	wlink system os2v2 name $@ file bin\e\bvprobe.obj,bin\e\bdm_gen9.obj,bin\e\bv_gen9.obj,bin\e\bv_vman.obj,bin\e\bv_pci.obj option quiet

bin\e\bvbench.obj: tools\bvbench.c
	wcc386 $(EFLAGS) -ox -fo=$@ tools\bvbench.c
bin\bvbench.exe: bin\e\bvbench.obj
	wlink system os2v2_pm name $@ file bin\e\bvbench.obj option quiet,stack=64k

bin\e\bvbright.obj: tools\bvbright.c $(HDRS)
	wcc386 $(EFLAGS) -fo=$@ tools\bvbright.c
bin\bvbright.exe: bin\e\bvbright.obj
	wlink system os2v2 name $@ file bin\e\bvbright.obj option quiet

bin\e\bvauto.obj: tools\bvauto.c $(HDRS)
	wcc386 $(EFLAGS) -fo=$@ tools\bvauto.c
bin\bvauto.exe: bin\e\bvauto.obj
	wlink system os2v2_pm name $@ file bin\e\bvauto.obj option quiet
