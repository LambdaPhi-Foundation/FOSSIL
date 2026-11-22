@rem build_examples.bat - Compile and run FOSSIL examples with Carnax
@rem Demonstrates EXTERN C calling convention (no native IO elements)
@rem Usage: build_examples.bat

@echo off
set CARNAX=target\debug\carnax.exe

echo Building Carnax compiler...
cargo build

echo.
echo ============================================
echo Example 1: Printing via EXTERN C (print_hello.fsl)
echo ============================================
%CARNAX% build examples\print_hello.fsl -o examples\print_hello.exe
examples\print_hello.exe

echo.
echo ============================================
echo Example 2: Reading input via EXTERN C (input_char.fsl)
echo ============================================
%CARNAX% build examples\input_char.fsl -o examples\input_char.exe
echo.
echo Running input_char (type a character, then press Enter):
examples\input_char.exe

echo.
echo ============================================
echo Example 3: Combined greeting (greet.fsl)
echo ============================================
%CARNAX% build examples\greet.fsl -o examples\greet.exe
echo.
echo Running greet:
examples\greet.exe

echo.
echo ============================================
echo Alternative: emit LLVM IR only (no Clang needed)
echo ============================================
%CARNAX% emit-ir examples\print_hello.fsl -o examples\print_hello.ll
echo Wrote LLVM IR to examples\print_hello.ll

echo.
echo Done.
