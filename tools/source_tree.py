"""A private copy of port/src that a check changes, builds against a CMake build and runs.

A check names a place by the text that stands there, never by the file: the text must occur once
in the whole tree, so a routine can move from one file to another without the checks noticing.
"""
from pathlib import Path
import re
import shlex
import shutil
import subprocess

SRC=Path('port/src')

# What a check counts and writes when the program ends (a destructor) stands in a section of its
# own: the host stops the game before that, and a stop puts the program's data back as they were
# at the start (os_state_restore: __data, __bss and __common).  macOS.
KEPT='#define KEPT __attribute__((section("__DATA,__kept")))\n'


def code(name):
    """What a check that has stand-ins for the drawing calls compiles of a file of the game:
    its types and routines, without the headers that declare the real calls."""
    source=SRC/(name+'.c')
    if not source.exists():
        return f'#include "{name}.h"\n'
    return ''.join(re.sub(r'^#include ".*\n','',path.read_text(),flags=re.M) for path in (SRC/(name+'.h'),source))


class SourceTree:
    def __init__(self, folder):
        self.folder=Path(folder)
        shutil.copytree('port/src',self.folder,dirs_exist_ok=True)
        self.text={}
        for path in sorted(Path('port/src').rglob('*.[ch]')):
            if not {'third_party','nuked'} & set(path.parts):
                self.text[path.relative_to('port/src').as_posix()]=path.read_text()
        self.changed={}

    def count(self, anchor):
        return sum(text.count(anchor) for text in self.text.values())

    def files(self, anchor):
        return [name for name,text in self.text.items() if anchor in text]

    def file_of(self, anchor):
        """The one file with this text, which may stand there several times."""
        found=self.files(anchor)
        assert len(found)==1,(anchor,found)
        return found[0]

    def write(self, name, text):
        # a switch of the check's own: from the environment, not from the program's options (OS_ alone)
        text=re.sub(r'(?<!\w)getenv\((?="(?!OS_|OPENSCREAMER_))','(getenv)(',text)
        self.text[name]=self.changed[name]=text

    def replace(self, anchor, new, every=False):
        """The one place with this text, or every place of the tree."""
        names=self.files(anchor)
        assert names and (every or self.count(anchor)==1),(anchor,names)
        for name in names:
            self.write(name,self.text[name].replace(anchor,new))

    def before(self, anchor, new):
        self.replace(anchor,new+anchor)

    def after(self, anchor, new):
        self.replace(anchor,anchor+new)

    def function(self, name):
        """The file of a routine's definition, where it begins and where its body begins."""
        found=[(file,m.start(),m.end()) for file,text in self.text.items()
               for m in re.finditer(r'^[a-z][\w *]*\b'+name+r'\([^;{}]*\)[^;{}()]*\{',text,re.M)]
        assert len(found)==1,(name,found)
        return found[0]

    def routine(self, name):
        """A routine's text, from its first line to its closing brace."""
        file,at,_=self.function(name)
        text=self.text[file]
        return text[at:text.index('\n}\n',at)+3]

    def before_function(self, name, new):
        file,at,_=self.function(name)
        self.write(file,self.text[file][:at]+new+self.text[file][at:])

    def enter_function(self, name, new):
        """The first lines of the routine's body."""
        file,_,at=self.function(name)
        self.write(file,self.text[file][:at]+new+self.text[file][at:])

    def prepend(self, anchor, new):
        """At the top of the file that has the anchor."""
        name=self.file_of(anchor)
        self.write(name,new+self.text[name])

    def append(self, anchor, new):
        name=self.file_of(anchor)
        self.write(name,self.text[name]+new)

    def part(self, first, last):
        """The text from one anchor to the next one of the same file."""
        text=self.text[self.file_of(first)]
        at=text.index(first)
        return text[at:text.index(last,at)]

    def dirty(self):
        """The changed .c files, and those that include a changed header, also through another one."""
        names=set(self.changed)
        while True:
            more={name for name,text in self.text.items() if name not in names and
                  any(i in names for i in re.findall(r'^\s*#\s*include "([^"]+)"',text,re.M))}
            if not more:
                return sorted(name for name in names if name.endswith('.c'))
            names|=more

    def link(self, build):
        for name,text in self.changed.items():
            (self.folder/name).write_text(text)
        return link_objects(build,self.folder,{name[:-2]:self.folder/name for name in self.dirty()})


def link_objects(build, folder, sources):
    """The program of this CMake build with some of its files compiled from other sources."""
    build=Path(build).resolve()
    target=build/'CMakeFiles/openscreamer.dir'
    flags=(target/'flags.make').read_text()
    def option(name):
        return shlex.split(re.search(r'^'+name+r' = (.*)$',flags,re.M)[1])
    link=shlex.split((target/'link.txt').read_text())
    jobs=[]
    for name,source in sources.items():
        obj=f'CMakeFiles/openscreamer.dir/src/{name}.c.o'
        if obj not in link:
            continue                    # a file this build leaves out, such as the 3Dfx stub
        settings=re.search(r'^# Custom options: '+re.escape(obj)+r'_OPTIONS = (.*)$',flags,re.M)
        extra=settings[1].split(';') if settings else []
        built=folder/(name.replace('/','-')+'-measured.o')
        jobs.append(([link[0],'-I'+str(folder),*option('C_DEFINES'),*option('C_INCLUDES'),*option('C_FLAGS'),*extra,
                      '-I'+str(Path('port/src').resolve()),'-c',source,'-o',built]))
        link[link.index(obj)]=str(built)
    assert jobs
    for at in range(0,len(jobs),4):
        running=[subprocess.Popen(job,cwd=build) for job in jobs[at:at+4]]
        assert not any([process.wait() for process in running]),'a changed file does not compile'
    link[link.index('-o')+1]=str(folder/'measured')
    subprocess.run(link,cwd=build,check=True)
    return folder/'measured'
