// SPDX-License-Identifier: MIT
//
// Copyright (c) 2025 Dietmar Planitzer
//

#ifndef KfsNode_h
#define KfsNode_h

#include <filesystem/Inode.h>
#include <ext/queue.h>

    
open_class(KfsNode, Inode,
    deque_node_t    inChain;
);
open_class_funcs(KfsNode, Inode,
);

#endif /* KfsNode_h */
