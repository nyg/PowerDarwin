#include <sys/types.h>
#include <sys/sysctl.h>
#include <mach/machine.h>
#include <stdio.h>
#include <unistd.h>

int main(int argc, char *argv[])
{
	cpu_type_t type = CPU_TYPE_POWERPC;

	if (argc < 2) {
		fprintf(stderr, "usage: ppcexec program [argument...]\n");
		return 64;
	}
	if (sysctlbyname("sysctl.proc_exec_affinity", NULL, NULL, &type, sizeof type) != 0) {
		perror("ppcexec: sysctl.proc_exec_affinity");
		return 71;
	}
	execvp(argv[1], argv + 1);
	perror(argv[1]);
	return 127;
}
