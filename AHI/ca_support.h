#ifndef _CA_SUPPORT_H_
#define _CA_SUPPORT_H_

#ifndef EXEC_LISTS_H
#include <exec/lists.h>
#endif

struct List *ChooserLabelsA(STRPTR *);
void FreeChooserLabels(struct List *);
struct List *ClickTabsA(STRPTR *);
void FreeClickTabs(struct List *);
struct List *BrowserNodesA(STRPTR *);
void FreeBrowserNodes(struct List *);
struct List *BrowserNodes2(STRPTR *, STRPTR *);
void FreeBrowserNodes2(struct List *);

#endif /* _CA_SUPPORT_H_ */

