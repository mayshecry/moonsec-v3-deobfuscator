static const OpcodeMapping opcode_mappings[] = {
    {"91909190", OP_MOVE, 0},
    {"1419090", OP_LOADK, 1},
    {"91902690", OP_LOADBOOL, 0},
    {"91902690291529", OP_LOADBOOL, 2},
    {"13909091", OP_LOADNIL, 0},
    {"91909290", OP_GETUPVAL, 0},
    {"91909390", OP_GETGLOBAL, 1},
    {"9190991909190", OP_GETTABLE, 0},
    {"91909919090", OP_GETTABLE, 3},
    {"93909190", OP_SETGLOBAL, 1},
    {"92909190", OP_SETUPVAL, 0},
    {"9919091909190", OP_SETTABLE, 0},
    {"99190919090", OP_SETTABLE, 3},
    {"99190909190", OP_SETTABLE, 4},
    {"991909090", OP_SETTABLE, 5},
    {"919033", OP_NEWTABLE, 0},
    {"909190911591990", OP_SELF, 3},
    {"90919091159199190", OP_SELF, 0},
    {"91901591909190", OP_ADD, 0},
    {"919015919090", OP_ADD, 3},
    {"919015909190", OP_ADD, 4},
    {"9190159090", OP_ADD, 5},
    {"91901691909190", OP_SUB, 0},
    {"919016919090", OP_SUB, 3},
    {"919016909190", OP_SUB, 4},
    {"9190169090", OP_SUB, 5},
    {"91901791909190", OP_MUL, 0},
    {"919017919090", OP_MUL, 3},
    {"919017909190", OP_MUL, 4},
    {"9190179090", OP_MUL, 5},
    {"91901891909190", OP_DIV, 0},
    {"919018919090", OP_DIV, 3},
    {"919018909190", OP_DIV, 4},
    {"9190189090", OP_DIV, 5},
    {"91901991909190", OP_MOD, 0},
    {"919019919090", OP_MOD, 3},
    {"919019909190", OP_MOD, 4},
    {"9190199090", OP_MOD, 5},
    {"91902091909190", OP_POW, 0},
    {"919020919090", OP_POW, 3},
    {"919020909190", OP_POW, 4},
    {"9190209090", OP_POW, 5},
    {"9190319190", OP_UNM, 0},
    {"9190349190", OP_NOT, 0},
    {"9190289190", OP_LEN, 0},
    {"909113159032919190", OP_CONCAT, 0},
    {"2990", OP_JMP, 6},
    {"101225919091902915292990", OP_EQ, 7},
    {"1012259190902915292990", OP_EQ, 8},
    {"1012259091902915292990", OP_EQ, 9},
    {"10122590902915292990", OP_EQ, 10},
    {"101226919091902915292990", OP_EQ, 11},
    {"1012269190902915292990", OP_EQ, 12},
    {"1012269091902915292990", OP_EQ, 13},
    {"10122690902915292990", OP_EQ, 14},
    {"2936352591909190901529", OP_EQ, 11},
    {"101221919091902915292990", OP_LT, 7},
    {"1012219091902915292990", OP_LT, 9},
    {"1012219190902915292990", OP_LT, 8},
    {"10122190902915292990", OP_LT, 10},
    {"101221919091902990291529", OP_LT, 11},
    {"1012219091902990291529", OP_LT, 13},
    {"1012219190902990291529", OP_LT, 12},
    {"10122190902990291529", OP_LT, 14},
    {"101223919091902915292990", OP_LE, 7},
    {"1012239091902915292990", OP_LE, 9},
    {"1012239190902915292990", OP_LE, 8},
    {"10122390902915292990", OP_LE, 10},
    {"101223919091902990291529", OP_LE, 11},
    {"1012239190902990291529", OP_LE, 12},
    {"1012239091902990291529", OP_LE, 13},
    {"10122390902990291529", OP_LE, 14},
    {"101291902915292990", OP_TEST, 15},
    {"10123491902915292990", OP_TEST, 16},
    {"9190101229152991902990", OP_TESTSET, 17},
    {"919010123429152991902990", OP_TESTSET, 18},
    {"149190", OP_CALL, 0},
    {"909114919115", OP_CALL, 0},
    {"9091149114511590", OP_CALL, 19},
    {"9014919115", OP_CALL, 0},
    {"90149114511590", OP_CALL, 19},
    {"9091149114511530", OP_CALL, 0},
    {"903314919115139015919", OP_CALL, 20},
    {"90911491", OP_CALL, 0},
    {"90141491301615133015919", OP_CALL, 0},
    {"901414919115301615133015919", OP_CALL, 19},
    {"9014149114511590301615133015919", OP_CALL, 19},
    {"90149114511530", OP_CALL, 0},
    {"9033149114511590139015919", OP_CALL, 21},
    {"9033149114511530139015919", OP_CALL, 20},
    {"90331491901315919", OP_CALL, 20},
    {"9014149114511530301615133015919", OP_CALL, 0},
    {"9027149114511590", OP_TAILCALL, 19},
    {"9027149114511530", OP_TAILCALL, 0},
    {"27149190", OP_TAILCALL, 0},
    {"27", OP_RETURN, 0},
    {"279190", OP_RETURN, 0},
    {"9027145130", OP_RETURN, 0},
    {"902714511590", OP_RETURN, 22},
    {"9027919115", OP_RETURN, 0},
    {"909115159191101122102391152990911524911529909115", OP_FORLOOP, 6},
    {"909191151011122210122291152990911521911529909115", OP_FORPREP, 23},
    {"909015331491911591139115991012912990291529", OP_TFORLOOP, 24},
    {"909113153014691", OP_SETLIST, 0},
    {"909113159014691", OP_SETLIST, 25},
    {"3313289132899910352512490999", OP_CLOSE, 0},
    {"990331473333927999999913902915299291012259916331991633299152891901483", OP_CLOSURE, 0},
    {"91901489903", OP_CLOSURE, 0},
    {"903016151330941691", OP_VARARG, 0},
    {"909013919416", OP_VARARG, 19},
};

static void apply_opcode_action(Instruction *instruction, int action)
{
    switch (action) {
    case 1:
        instruction->b--;
        break;
    case 2:
        instruction->c = 1;
        break;
    case 3:
        instruction->c += 255;
        break;
    case 4:
        instruction->b += 255;
        break;
    case 5:
        instruction->b += 255;
        instruction->c += 255;
        break;
    case 6:
        instruction->b -= instruction->pc + 1;
        break;
    case 7:
        instruction->b = instruction->a;
        instruction->a = 0;
        break;
    case 8:
        instruction->b = instruction->a;
        instruction->a = 0;
        instruction->c += 255;
        break;
    case 9:
        instruction->b = instruction->a + 255;
        instruction->a = 0;
        break;
    case 10:
        instruction->b = instruction->a + 255;
        instruction->a = 0;
        instruction->c += 255;
        break;
    case 11:
        instruction->b = instruction->a;
        instruction->a = 1;
        break;
    case 12:
        instruction->b = instruction->a;
        instruction->a = 1;
        instruction->c += 255;
        break;
    case 13:
        instruction->b = instruction->a + 255;
        instruction->a = 1;
        break;
    case 14:
        instruction->b = instruction->a + 255;
        instruction->a = 1;
        instruction->c += 255;
        break;
    case 15:
        instruction->b = 0;
        instruction->c = 0;
        break;
    case 16:
        instruction->b = 0;
        instruction->c = 1;
        break;
    case 17:
        instruction->b = instruction->c;
        instruction->c = 0;
        break;
    case 18:
        instruction->b = instruction->c;
        instruction->c = 1;
        break;
    case 19:
        instruction->b -= instruction->a - 1;
        break;
    case 20:
        instruction->c -= instruction->a - 2;
        break;
    case 21:
        instruction->b -= instruction->a - 1;
        instruction->c -= instruction->a - 2;
        break;
    case 22:
        instruction->b += 2;
        break;
    case 23:
        instruction->b -= instruction->pc + 2;
        break;
    case 24:
        instruction->b = 0;
        break;
    case 25:
        instruction->b -= instruction->a;
        break;
    default:
        break;
    }
}
