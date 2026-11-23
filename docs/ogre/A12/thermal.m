// Prints NSProcessInfo.thermalState: 0 nominal, 1 fair, 2 serious, 3 critical.
#import <Foundation/Foundation.h>
int main(void) { printf("%ld\n", (long)[[NSProcessInfo processInfo] thermalState]); return 0; }
