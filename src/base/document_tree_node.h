/****************************************************************************
** Copyright (c) 2016, Fougue SAS <https://www.fougue.pro>
** Modifications Copyright (c) 2026, Cranyozen
** SPDX-License-Identifier: BSD-2-Clause
****************************************************************************/

#pragma once

#include "document_ptr.h"
#include "libtree.h"

namespace Vexo {

// Provides a convenient item for model tree nodes within a Document object
class DocumentTreeNode {
public:
    DocumentTreeNode() = default;
    DocumentTreeNode(const DocumentPtr& docPtr, TreeNodeId nodeId);

    bool isValid() const;
    static const DocumentTreeNode& null();

    TDF_Label label() const;
    bool isEntity() const;
    bool isLeaf() const;

    const DocumentPtr& document() const { return m_document; }
    TreeNodeId id() const { return m_id; }

    bool operator==(const DocumentTreeNode& other) const;

private:
    DocumentPtr m_document; // TODO Document* or Document::identifier instead ?
    TreeNodeId m_id = 0;
};

} // namespace Vexo
