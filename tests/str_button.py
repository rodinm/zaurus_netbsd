from pathlib import Path
import subprocess
s=Path('experimental/str/str.c').read_text()
code="""#include <stdbool.h>
#include <assert.h>
static unsigned mock_ticks;
#define getticks() mock_ticks
""" + s[s.index('static volatile unsigned presses'):s.index('static int\nbutton_poll(')] + """
int main(void){
    mock_ticks=100;
    assert(!str_power_button(true,false));
    assert(!str_power_button(false,false));
    listener_until=700;
    assert(!str_power_button(true,false));
    assert(str_power_button(false,false) && presses==1);
    assert(!str_power_button(true,false));
    assert(!str_power_button(false,true) && presses==1);
    ignore_until=200;
    assert(str_power_button(true,false));
    mock_ticks=300;
    assert(str_power_button(false,false) && presses==1);
    mock_ticks=701;
    assert(!str_power_button(true,false));
    assert(!str_power_button(false,false) && presses==1);
}
"""
subprocess.run(['cc','-Wall','-Werror','-x','c','-','-o','build/test-str-button'],input=code,text=True,check=True)
subprocess.run(['build/test-str-button'],check=True)
