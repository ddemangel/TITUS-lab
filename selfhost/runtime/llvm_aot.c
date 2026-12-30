/* Build helper for systems with the LLVM 19 shared library but no llc.
   Only the helper links LLVM. Use the baseline CPU for checked applications.
   The checked-in SIMD module is dispatched separately after a CPU probe.
   The declarations below use the C API from llvm-c/{Core,IRReader,Analysis,
   TargetMachine,Transforms/PassBuilder}. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
typedef struct LLVMOpaqueContext *Ctx;
typedef struct LLVMOpaqueMemoryBuffer *Buffer;
typedef struct LLVMOpaqueModule *Module;
typedef struct LLVMTarget *Target;
typedef struct LLVMOpaqueTargetMachine *Machine;
typedef struct LLVMOpaquePassBuilderOptions *Options;
typedef struct LLVMOpaqueError *Error;
extern void LLVMInitializeX86TargetInfo(void), LLVMInitializeX86Target(void);
extern void LLVMInitializeX86TargetMC(void), LLVMInitializeX86AsmPrinter(void);
extern Ctx LLVMContextCreate(void);
extern void LLVMContextDispose(Ctx);
extern int LLVMCreateMemoryBufferWithContentsOfFile(const char *, Buffer *, char **);
extern int LLVMParseIRInContext(Ctx, Buffer, Module *, char **);
extern int LLVMVerifyModule(Module, int, char **);
extern int LLVMGetTargetFromTriple(const char *, Target *, char **);
extern Machine LLVMCreateTargetMachine(Target, const char *, const char *, const char *, int, int, int);
typedef struct LLVMOpaqueTargetData *Layout;
extern Layout LLVMCreateTargetDataLayout(Machine);
extern char *LLVMCopyStringRepOfTargetData(Layout);
extern void LLVMSetTarget(Module,const char *);
extern void LLVMSetDataLayout(Module,const char *);
extern void LLVMDisposeTargetData(Layout);
extern void LLVMDisposeMessage(char *);
extern Options LLVMCreatePassBuilderOptions(void);
extern Error LLVMRunPasses(Module, const char *, Machine, Options);
extern char *LLVMGetErrorMessage(Error);
extern int LLVMTargetMachineEmitToFile(Machine, Module, char *, int, char **);
extern void LLVMDisposePassBuilderOptions(Options);
extern void LLVMDisposeTargetMachine(Machine);
extern void LLVMDisposeModule(Module);
static void die(const char *msg) {
    fprintf(stderr, "LLVM AOT failed: %s\n",msg?msg:"unknown error");
    exit(1);
}
int main(int argc, char **argv){
    int vector=argc==4 && !strcmp(argv[3],"--avx2");
    if(argc!=3 && !vector)die("expected IR file and object path");
    LLVMInitializeX86TargetInfo(); LLVMInitializeX86Target();
    LLVMInitializeX86TargetMC(); LLVMInitializeX86AsmPrinter();
    Ctx context=LLVMContextCreate();
    char *message=NULL;
    Buffer input;
    Module module;
    if(LLVMCreateMemoryBufferWithContentsOfFile(argv[1],&input,&message))die(message);
    if(LLVMParseIRInContext(context,input,&module,&message))die(message);
    enum { ReturnStatus=2, Aggressive=3, PIC=2, DefaultModel=0, ObjectFile=1 };
    if(LLVMVerifyModule(module,ReturnStatus,&message))die(message);
    Target target;
    const char *triple="x86_64-pc-linux-gnu";
    if(LLVMGetTargetFromTriple(triple,&target,&message))die(message);
    Machine machine=LLVMCreateTargetMachine(target,triple,"x86-64",vector?"+avx2":"",Aggressive,PIC,DefaultModel);
    if(!machine)die("unsupported target");
    Layout layout=LLVMCreateTargetDataLayout(machine);
    char *spec=LLVMCopyStringRepOfTargetData(layout);
    LLVMSetTarget(module,triple);
    LLVMSetDataLayout(module,spec);
    LLVMDisposeMessage(spec);
    LLVMDisposeTargetData(layout);
    Options options=LLVMCreatePassBuilderOptions();
    Error error=LLVMRunPasses(module,"default<O3>",machine,options);
    if(error)die(LLVMGetErrorMessage(error));
    if(LLVMVerifyModule(module,ReturnStatus,&message))die(message);
    if(LLVMTargetMachineEmitToFile(machine,module,argv[2],ObjectFile,&message))die(message);
    LLVMDisposePassBuilderOptions(options); LLVMDisposeTargetMachine(machine);
    LLVMDisposeModule(module); LLVMContextDispose(context);
    return 0;
}
