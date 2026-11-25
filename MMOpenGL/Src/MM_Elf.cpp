/*=============================================================================
	MM_Elf.cpp: what the Linux build needs to patch the engine's code.

	On Linux the engine's libraries call one another (and their own exported
	functions) through the PLT: a call goes to a stub that jumps through a
	slot in the library's GOT, filled with the function's address when it is
	bound. So the calls a library makes to a function can be moved all at
	once by changing that one slot (MMElfGotSlot), and a single call can be
	told by its target, the function's PLT stub (MMElfIsPltCallTo).

	MMElfProtect changes the protection of the pages a range is on and gives
	back what it was, read from /proc/self/maps, so it is put back exactly
	(text stays read+execute, relro data read-only).

	Nothing here on Windows (MM_ActorHook.cpp and MM_Time.cpp use
	VirtualProtect and the PE headers there).
=============================================================================*/

#include "OpenGLDrv.h"
#include "UTGLROpenGL.h"

#ifndef _WIN32
#include <link.h>
#include <elf.h>
#include <sys/mman.h>
#include <unistd.h>
#include <string.h>
#include <stdio.h>

struct FMMElfFind
{
	const char* Lib;      // the file's name, without its folder (e.g. "Render.so")
	ElfW(Addr)  Base;
	const ElfW(Phdr)* Phdr;
	int         NumPhdr;
	bool        Found;
};

static int MMElfFindOne(struct dl_phdr_info* Info, size_t, void* Data)
{
	FMMElfFind* F = (FMMElfFind*)Data;
	const char* Name = Info->dlpi_name ? Info->dlpi_name : "";
	const char* Slash = strrchr(Name, '/');
	if (strcmp(Slash ? Slash + 1 : Name, F->Lib) != 0)
		return 0;
	F->Base = Info->dlpi_addr;
	F->Phdr = Info->dlpi_phdr;
	F->NumPhdr = Info->dlpi_phnum;
	F->Found = true;
	return 1;
}

// A loaded library's base address and, if asked, its executable segment.
bool MMElfLib(const char* Lib, BYTE*& Base, BYTE** Text, SIZE_T* TextSize)
{
	FMMElfFind F = { Lib, 0, nullptr, 0, false };
	dl_iterate_phdr(MMElfFindOne, &F);
	if (!F.Found)
		return false;
	Base = (BYTE*)F.Base;
	if (Text)
	{
		*Text = nullptr;
		for (int i = 0; i < F.NumPhdr; i++)
			if (F.Phdr[i].p_type == PT_LOAD && (F.Phdr[i].p_flags & PF_X))
			{
				*Text = Base + F.Phdr[i].p_vaddr;
				*TextSize = F.Phdr[i].p_memsz;
				break;
			}
	}
	return true;
}

// The GOT slot through which Lib calls Sym (a JUMP_SLOT or GLOB_DAT
// relocation of Lib's naming it), or null.
void** MMElfGotSlot(const char* Lib, const char* Sym)
{
	FMMElfFind F = { Lib, 0, nullptr, 0, false };
	dl_iterate_phdr(MMElfFindOne, &F);
	if (!F.Found)
		return nullptr;
	const ElfW(Dyn)* Dyn = nullptr;
	for (int i = 0; i < F.NumPhdr; i++)
		if (F.Phdr[i].p_type == PT_DYNAMIC)
			Dyn = (const ElfW(Dyn)*)(F.Base + F.Phdr[i].p_vaddr);
	if (!Dyn)
		return nullptr;
	const ElfW(Sym)* SymTab = nullptr;
	const char* StrTab = nullptr;
	const ElfW(Rela)* JmpRel = nullptr; size_t JmpRelSize = 0;
	const ElfW(Rela)* Rela = nullptr;   size_t RelaSize = 0;
	// the loader has made these absolute already (glibc does, for the
	// tables it uses); a value below the base is still an offset
	auto Abs = [&](ElfW(Addr) V) { return V < F.Base ? V + F.Base : V; };
	for (const ElfW(Dyn)* D = Dyn; D->d_tag != DT_NULL; D++)
		switch (D->d_tag)
		{
			case DT_SYMTAB:   SymTab = (const ElfW(Sym)*)Abs(D->d_un.d_ptr); break;
			case DT_STRTAB:   StrTab = (const char*)Abs(D->d_un.d_ptr); break;
			case DT_JMPREL:   JmpRel = (const ElfW(Rela)*)Abs(D->d_un.d_ptr); break;
			case DT_PLTRELSZ: JmpRelSize = D->d_un.d_val; break;
			case DT_RELA:     Rela = (const ElfW(Rela)*)Abs(D->d_un.d_ptr); break;
			case DT_RELASZ:   RelaSize = D->d_un.d_val; break;
		}
	if (!SymTab || !StrTab)
		return nullptr;
	const ElfW(Rela)* Tables[2] = { JmpRel, Rela };
	const size_t Sizes[2] = { JmpRelSize, RelaSize };
	for (int t = 0; t < 2; t++)
		for (size_t i = 0; Tables[t] && i < Sizes[t] / sizeof(ElfW(Rela)); i++)
		{
			const ElfW(Rela)& R = Tables[t][i];
			const unsigned Type = ELF64_R_TYPE(R.r_info);
			if (Type != R_X86_64_JUMP_SLOT && Type != R_X86_64_GLOB_DAT)
				continue;
			const ElfW(Sym)& S = SymTab[ELF64_R_SYM(R.r_info)];
			if (strcmp(StrTab + S.st_name, Sym) == 0)
				return (void**)(F.Base + R.r_offset);
		}
	return nullptr;
}

// Whether the 5-byte call at P (E8 rel32) goes to a PLT stub that jumps
// through Slot: "jmp *rel32(%rip)" (FF 25), maybe after endbr64 (F3 0F 1E FA)
// and a bnd prefix (F2), as .plt and .plt.sec stubs are.
bool MMElfIsPltCallTo(const BYTE* P, void** Slot, const BYTE* Lo, const BYTE* Hi)
{
	if (P[0] != 0xE8)
		return false;
	const BYTE* T = P + 5 + *(const INT*)(P + 1);
	// a 0xE8 inside another instruction points anywhere: only a target
	// within the library's code is read
	if (T < Lo || T + 14 > Hi)
		return false;
	for (int o = 0; o < 8; o++)
		if (T[o] == 0xFF && T[o + 1] == 0x25)
			return (void**)(T + o + 6 + *(const INT*)(T + o + 2)) == Slot;
	return false;
}

// The protection of the page At is on, from /proc/self/maps (PROT_*), or -1.
static int MMElfPageProt(const void* At)
{
	FILE* M = fopen("/proc/self/maps", "r");
	if (!M)
		return -1;
	char Line[512];
	int Prot = -1;
	while (fgets(Line, sizeof(Line), M))
	{
		unsigned long Lo = 0, Hi = 0;
		char P[5] = "";
		if (sscanf(Line, "%lx-%lx %4s", &Lo, &Hi, P) != 3)
			continue;
		if ((unsigned long)At < Lo || (unsigned long)At >= Hi)
			continue;
		Prot = (P[0] == 'r' ? PROT_READ : 0) | (P[1] == 'w' ? PROT_WRITE : 0) | (P[2] == 'x' ? PROT_EXEC : 0);
		break;
	}
	fclose(M);
	return Prot;
}

// Writes Size bytes at At, whatever its pages' protection, and puts that
// back. The pages are made writable (keeping execute where it was) only for
// the write.
bool MMElfWrite(void* At, const void* From, SIZE_T Size)
{
	const uintptr_t PageSize = (uintptr_t)sysconf(_SC_PAGESIZE);
	const uintptr_t First = (uintptr_t)At & ~(PageSize - 1);
	const uintptr_t Last = ((uintptr_t)At + Size - 1) & ~(PageSize - 1);
	int Was[4];
	const int Pages = (int)((Last - First) / PageSize) + 1;
	if (Pages > 4)
		return false;
	for (int i = 0; i < Pages; i++)
	{
		Was[i] = MMElfPageProt((void*)(First + i * PageSize));
		if (Was[i] < 0 || mprotect((void*)(First + i * PageSize), PageSize, Was[i] | PROT_READ | PROT_WRITE) != 0)
		{
			for (int k = 0; k < i; k++)
				mprotect((void*)(First + k * PageSize), PageSize, Was[k]);
			return false;
		}
	}
	appMemcpy(At, From, Size);
	__builtin___clear_cache((char*)At, (char*)At + Size);
	for (int i = 0; i < Pages; i++)
		mprotect((void*)(First + i * PageSize), PageSize, Was[i]);
	return true;
}
#endif
