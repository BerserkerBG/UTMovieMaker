# Core's inline UObject::operator delete has a guard block whose name
# (__FUNC_NAME__) Core exports under MSVC's scope numbering; clang numbers
# that scope one higher, so the import it asks for is provided here.
	.section .rdata,"dr"
	.p2align 3
	.globl "__imp_?__FUNC_NAME__@?3???3UObject@@SAXPEAX_K@Z@4QB_WB"
"__imp_?__FUNC_NAME__@?3???3UObject@@SAXPEAX_K@Z@4QB_WB":
	.quad mm_delete_name
mm_delete_name:
	.short 'U','O','b','j','e','c','t',':',':','o','p','e','r','a','t','o','r',' ','d','e','l','e','t','e',0
