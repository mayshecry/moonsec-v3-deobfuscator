#ifndef MOONSEC_CONTROL_FLOW_H
#define MOONSEC_CONTROL_FLOW_H

#include "ast.h"

Node *control_flow_rewrite(Node *root, char *error, size_t error_size);

#endif
