"""Resolve offline MFC ordinal imports using matching Microsoft symbols."""
import argparse
import ctypes as C
from ctypes import wintypes as W
import json
from pathlib import Path
import re
import struct
import sys

sys.dont_write_bytecode = True
from check_display_bridge import PE


class Symbol(C.Structure):
    _fields_ = [('SizeOfStruct',W.ULONG),('TypeIndex',W.ULONG),
                ('Reserved',C.c_ulonglong*2),('Index',W.ULONG),('Size',W.ULONG),
                ('ModBase',C.c_ulonglong),('Flags',W.ULONG),('Value',C.c_ulonglong),
                ('Address',C.c_ulonglong),('Register',W.ULONG),('Scope',W.ULONG),
                ('Tag',W.ULONG),('NameLen',W.ULONG),('MaxNameLen',W.ULONG),('Name',C.c_char*1)]


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--host',type=Path,required=True)
    parser.add_argument('--mfc',type=Path,required=True)
    parser.add_argument('--symbols-dir',type=Path,required=True)
    parser.add_argument('--output',type=Path,required=True)
    parser.add_argument('--dbghelp',type=Path)
    args = parser.parse_args()
    if args.output.resolve().is_relative_to(Path(__file__).resolve().parents[2]):
        raise ValueError('Diagnostic output must be external')
    host,mfc = PE(args.host),PE(args.mfc)
    root=mfc.offset(mfc.u32(mfc.optional+112))
    first,count=mfc.u32(root+16),mfc.u32(root+20)
    functions=mfc.offset(mfc.u32(root+28))
    ordinals={first+i:mfc.u32(functions+i*4) for i in range(count)}
    imports=[]
    start=host.offset(host.u32(host.optional+120))
    for cursor in range(start,start+host.u32(host.optional+124),20):
        thunk,_,_,library,_=struct.unpack_from('<IIIII',host.data,cursor)
        if not library:break
        if host.string(library).lower()!=args.mfc.name.lower() or not thunk:continue
        offset=host.offset(thunk)
        for i in range(20000):
            value=struct.unpack_from('<Q',host.data,offset+i*8)[0]
            if not value:break
            if value>>63:imports.append(value&0xffff)
    kernel=C.WinDLL('kernel32',use_last_error=True)
    kernel.GetCurrentProcess.restype=W.HANDLE
    process=kernel.GetCurrentProcess()
    dbg=C.WinDLL(str(args.dbghelp.resolve()) if args.dbghelp else 'dbghelp',use_last_error=True)
    dbg.SymSetOptions.argtypes=[W.DWORD]
    dbg.SymInitializeW.argtypes=[W.HANDLE,W.LPCWSTR,W.BOOL]
    dbg.SymLoadModuleExW.argtypes=[W.HANDLE,W.HANDLE,W.LPCWSTR,W.LPCWSTR,C.c_ulonglong,W.DWORD,C.c_void_p,W.DWORD]
    dbg.SymLoadModuleExW.restype=C.c_ulonglong
    dbg.SymFromAddr.argtypes=[W.HANDLE,C.c_ulonglong,C.POINTER(C.c_ulonglong),C.POINTER(Symbol)]
    dbg.SymCleanup.argtypes=[W.HANDLE]
    messages=[]
    callback_type=C.WINFUNCTYPE(W.BOOL,W.HANDLE,W.ULONG,C.c_ulonglong,C.c_ulonglong)
    @callback_type
    def message(_process,action,data,_context):
        if action==0x10000000 and data and len(messages)<100:
            messages.append(C.string_at(data).decode('utf-8',errors='replace'))
        return False
    dbg.SymRegisterCallback64.argtypes=[W.HANDLE,callback_type,C.c_ulonglong]
    dbg.SymSetOptions(0x2|0x200|0x400|0x80000000)
    if not dbg.SymInitializeW(process,str(args.symbols_dir.resolve()),False):raise C.WinError(C.get_last_error())
    dbg.SymRegisterCallback64(process,message,0)
    result=[]
    failures=[]
    try:
        base=dbg.SymLoadModuleExW(process,None,str(args.mfc.resolve()),'mfc140u',0x180000000,mfc.u32(mfc.optional+56),None,0)
        if not base:raise C.WinError(C.get_last_error())
        for ordinal in imports:
            buffer=C.create_string_buffer(C.sizeof(Symbol)+4096)
            symbol=C.cast(buffer,C.POINTER(Symbol))
            symbol.contents.SizeOfStruct=C.sizeof(Symbol)
            symbol.contents.MaxNameLen=4096
            displacement=C.c_ulonglong()
            rva=ordinals.get(ordinal,0)
            if rva and dbg.SymFromAddr(process,base+rva,C.byref(displacement),symbol):
                name=C.string_at(C.addressof(buffer)+Symbol.Name.offset,symbol.contents.NameLen).decode('utf-8',errors='replace')
                result.append({'ordinal':ordinal,'rva':rva,'name':name,'displacement':displacement.value})
            elif len(failures)<3:
                failures.append({'ordinal':ordinal,'rva':rva,'error':C.get_last_error()})
    finally:
        dbg.SymCleanup(process)
    args.output.parent.mkdir(parents=True,exist_ok=True)
    args.output.write_text(json.dumps(result,ensure_ascii=False,indent=2),'utf-8')
    args.output.with_suffix('.debug.json').write_text(json.dumps(messages,ensure_ascii=False,indent=2),'utf-8')
    matches=[item for item in result if re.search('D2D|RenderTarget|DrawText|TextLayout|TextFormat|DirectWrite',item['name'])]
    print(json.dumps({'ordinalImports':len(imports),'resolved':len(result),'displayMatches':len(matches),'failures':failures}))
    for item in matches[:25]:print(item['name'])


if __name__=='__main__':main()
