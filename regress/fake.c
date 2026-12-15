/* What the host tests share: exec lists and memory, tag lists, and main().
   Every test has its own process, so one that hangs or crashes doesn't hide the
   others. */

int failed, live;
int left = -1;                  /* so many got() succeed, the next one fails */

void NewList(struct List *l)
{
  l->lh_Head = (struct Node *) &l->lh_Tail;
  l->lh_Tail = NULL;
  l->lh_TailPred = (struct Node *) &l->lh_Head;
}

static void insert_before(struct Node *next, struct Node *n)
{
  n->ln_Succ = next;
  n->ln_Pred = next->ln_Pred;
  n->ln_Pred->ln_Succ = n;
  next->ln_Pred = n;
}

void AddHead(struct List *l, struct Node *n)
{
  insert_before(l->lh_Head, n);
}

void AddTail(struct List *l, struct Node *n)
{
  insert_before((struct Node *) &l->lh_Tail, n);
}

void Enqueue(struct List *l, struct Node *n)
{
  struct Node *next = l->lh_Head;

  while(next->ln_Succ && next->ln_Pri >= n->ln_Pri) next = next->ln_Succ;
  insert_before(next, n);
}

void Remove(struct Node *n)
{
  n->ln_Pred->ln_Succ = n->ln_Succ;
  n->ln_Succ->ln_Pred = n->ln_Pred;
}

struct Node *RemHead(struct List *l)
{
  struct Node *n = l->lh_Head;

  if(!n->ln_Succ) return NULL;
  Remove(n);
  return n;
}

struct Node *RemTail(struct List *l)
{
  struct Node *n = l->lh_TailPred;

  if(!n->ln_Pred) return NULL;
  Remove(n);
  return n;
}

int got(void)                          { return left < 0 || left-- > 0; }

/* Nobody has a gigabyte. The sanitizer fills what malloc() returns. */
APTR AllocVec(ULONG size, ULONG flags)
{
  if(size >= 1 << 30 || !got()) return NULL;
  live++;
  return flags & MEMF_CLEAR ? calloc(1, size) : malloc(size);
}

void FreeVec(APTR p)                   { if(p) live--; free(p); }
void CopyMem(APTR from, APTR to, ULONG size) { memcpy(to, from, size); }

struct TagItem *NextTagItem(struct TagItem **t)
{
  while((*t)->ti_Tag == TAG_MORE) *t = (struct TagItem *) (*t)->ti_Data;
  return (*t)->ti_Tag != TAG_DONE ? (*t)++ : NULL;
}

ULONG GetTagData(Tag tag, ULONG value, struct TagItem *tags)
{
  struct TagItem *t;

  while((t = NextTagItem(&tags)))
  {
    if(t->ti_Tag == tag) return t->ti_Data;
  }
  return value;
}

int main(void)
{
  const struct Test *t;
  int status, rc = 0;

  for(t = tests; t->name; t++)
  {
    printf("%s\n", t->name);
    fflush(stdout);

    if(fork() == 0)
    {
      alarm(5);
      setup();
      t->func();
      fflush(stdout);
      _exit(failed);
    }

    wait(&status);
    if(status) rc = 1;
    printf("  %s\n", status == 0 ? "PASS" : WIFSIGNALED(status)
                     && WTERMSIG(status) == SIGALRM ? "FAIL (hangs)" : "FAIL");
  }
  return rc;
}
