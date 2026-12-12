#include "BotPath.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define BOT_PATH_STRAIGHT 10
#define BOT_PATH_DIAGONAL 14

Bool BotGridInit(BotGrid* Grid, Int32 Width, Int32 Height) {
    Grid->Width = Width;
    Grid->Height = Height;
    Grid->Blocked = (Width > 0 && Height > 0) ? calloc((size_t)Width * (size_t)Height, 1) : NULL;
    return Grid->Blocked != NULL;
}

Bool BotGridLoad(BotGrid* Grid, CString Path) {
    memset(Grid, 0, sizeof(*Grid));
    FILE* File = fopen(Path, "rb");
    if (!File) return false;
    UInt32 Size[2] = { 0, 0 };
    Bool Success = fread(Size, sizeof(Size), 1, File) == 1 && Size[0] > 0 && Size[1] > 0 &&
        Size[0] <= 4096 && Size[1] <= 4096 && BotGridInit(Grid, (Int32)Size[0], (Int32)Size[1]) &&
        fread(Grid->Blocked, 1, (size_t)Size[0] * Size[1], File) == (size_t)Size[0] * Size[1];
    fclose(File);
    if (!Success) BotGridFree(Grid);
    return Success;
}

Void BotGridFree(BotGrid* Grid) {
    free(Grid->Blocked);
    memset(Grid, 0, sizeof(*Grid));
}

Void BotGridSetBlocked(BotGrid* Grid, Int32 X, Int32 Y, Bool Blocked) {
    if (X < 0 || Y < 0 || X >= Grid->Width || Y >= Grid->Height) return;
    Grid->Blocked[X + Y * Grid->Width] = Blocked ? 1 : 0;
}

Bool BotGridIsBlocked(const BotGrid* Grid, Int32 X, Int32 Y) {
    if (!Grid->Blocked || X < 0 || Y < 0 || X >= Grid->Width || Y >= Grid->Height) return true;
    return Grid->Blocked[X + Y * Grid->Width] != 0;
}

Bool BotPathWithinRange(Int32 X, Int32 Y, Int32 TargetX, Int32 TargetY, Int32 Range) {
    return abs(X - TargetX) <= Range && abs(Y - TargetY) <= Range;
}

static Int32 BotPathHeuristic(Int32 X, Int32 Y, Int32 TargetX, Int32 TargetY) {
    Int32 DX = abs(X - TargetX), DY = abs(Y - TargetY);
    Int32 Low = DX < DY ? DX : DY, High = DX < DY ? DY : DX;
    return Low * BOT_PATH_DIAGONAL + (High - Low) * BOT_PATH_STRAIGHT;
}

typedef struct {
    Int32 Cost;
    Int32 Node;
} BotPathEntry;

/* Binary min-heap on Cost. */
static Void BotHeapPush(BotPathEntry* Heap, Int32* Count, BotPathEntry Entry) {
    Int32 Index = (*Count)++;
    Heap[Index] = Entry;
    while (Index > 0) {
        Int32 Parent = (Index - 1) / 2;
        if (Heap[Parent].Cost <= Heap[Index].Cost) break;
        BotPathEntry Swap = Heap[Parent];
        Heap[Parent] = Heap[Index];
        Heap[Index] = Swap;
        Index = Parent;
    }
}

static BotPathEntry BotHeapPop(BotPathEntry* Heap, Int32* Count) {
    BotPathEntry Top = Heap[0];
    Heap[0] = Heap[--(*Count)];
    Int32 Index = 0;
    for (;;) {
        Int32 Left = Index * 2 + 1, Right = Left + 1, Smallest = Index;
        if (Left < *Count && Heap[Left].Cost < Heap[Smallest].Cost) Smallest = Left;
        if (Right < *Count && Heap[Right].Cost < Heap[Smallest].Cost) Smallest = Right;
        if (Smallest == Index) break;
        BotPathEntry Swap = Heap[Smallest];
        Heap[Smallest] = Heap[Index];
        Heap[Index] = Swap;
        Index = Smallest;
    }
    return Top;
}

Int32 BotPathFind(const BotGrid* Grid, Int32 StartX, Int32 StartY, Int32 TargetX, Int32 TargetY, Int32 Range,
    BotPoint* Out, Int32 Max) {
    if (BotPathWithinRange(StartX, StartY, TargetX, TargetY, Range)) return 0;
    if (BotGridIsBlocked(Grid, StartX, StartY) && (StartX < 0 || StartY < 0 || StartX >= Grid->Width || StartY >= Grid->Height)) return 0;

    Int32 Total = Grid->Width * Grid->Height;
    Int32* Cost = malloc(sizeof(Int32) * (size_t)Total);
    Int32* Parent = malloc(sizeof(Int32) * (size_t)Total);
    BotPathEntry* Heap = malloc(sizeof(BotPathEntry) * (size_t)Total * 8);
    if (!Cost || !Parent || !Heap) {
        free(Cost); free(Parent); free(Heap);
        return 0;
    }
    for (Int32 Index = 0; Index < Total; Index++) {
        Cost[Index] = INT32_MAX;
        Parent[Index] = -1;
    }

    static const Int32 Steps[8][2] = { {1,0}, {-1,0}, {0,1}, {0,-1}, {1,1}, {1,-1}, {-1,1}, {-1,-1} };
    Int32 Start = StartX + StartY * Grid->Width, Goal = -1, HeapCount = 0;
    Cost[Start] = 0;
    BotHeapPush(Heap, &HeapCount, (BotPathEntry){ BotPathHeuristic(StartX, StartY, TargetX, TargetY), Start });

    while (HeapCount > 0) {
        BotPathEntry Entry = BotHeapPop(Heap, &HeapCount);
        Int32 X = Entry.Node % Grid->Width, Y = Entry.Node / Grid->Width;
        if (Entry.Cost - BotPathHeuristic(X, Y, TargetX, TargetY) > Cost[Entry.Node]) continue;
        if (BotPathWithinRange(X, Y, TargetX, TargetY, Range)) {
            Goal = Entry.Node;
            break;
        }
        for (Int32 Step = 0; Step < 8; Step++) {
            Int32 NX = X + Steps[Step][0], NY = Y + Steps[Step][1];
            if (BotGridIsBlocked(Grid, NX, NY)) continue;
            Bool Diagonal = Steps[Step][0] && Steps[Step][1];
            if (Diagonal && (BotGridIsBlocked(Grid, NX, Y) || BotGridIsBlocked(Grid, X, NY))) continue;
            Int32 Next = NX + NY * Grid->Width;
            Int32 NextCost = Cost[Entry.Node] + (Diagonal ? BOT_PATH_DIAGONAL : BOT_PATH_STRAIGHT);
            if (NextCost >= Cost[Next] || HeapCount >= Total * 8) continue;
            Cost[Next] = NextCost;
            Parent[Next] = Entry.Node;
            BotHeapPush(Heap, &HeapCount, (BotPathEntry){ NextCost + BotPathHeuristic(NX, NY, TargetX, TargetY), Next });
        }
    }

    Int32 Count = 0;
    if (Goal >= 0) {
        for (Int32 Node = Goal; Node != Start; Node = Parent[Node]) Count++;
        if (Count > Max) Count = 0;
        Int32 Position = Count;
        for (Int32 Node = Goal; Count && Node != Start; Node = Parent[Node]) {
            Out[--Position] = (BotPoint){ (Int16)(Node % Grid->Width), (Int16)(Node / Grid->Width) };
        }
    }
    free(Cost); free(Parent); free(Heap);
    return Count;
}
