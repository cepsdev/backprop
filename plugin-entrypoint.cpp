
#include <stdlib.h>
#include <iostream>
#include <ctype.h>
#include <chrono>
#include <sstream>
#include <mutex>
#include <thread>
#include <condition_variable>
#include <queue>
#include <unordered_map>
#include <sys/socket.h>
#include <sys/types.h>
#include <netdb.h>
#include <stdlib.h>
#include <map>
#include <algorithm>
#include <future>

#include "ceps_ast.hh"
#include "core/include/state_machine_simulation_core.hpp"

static bool BACKPROP_DEBUG_MODE{true};

namespace cepsplugin{
    static Ism4ceps_plugin_interface* plugin_master = nullptr;
    static const std::string version_info = "backprop v0.1";
    static constexpr bool print_debug_info{true};
    ceps::ast::node_t plugin_entrypoint(ceps::ast::node_callparameters_t params);
}

struct computation_graph{
    std::unordered_map<std::string,size_t> lhs_ids;
    std::vector<ceps::ast::node_t> equations;
};

template<typename T>
 void for_all_leaves_in_expression(ceps::ast::node_t e, T f){
    using namespace ceps::ast;
    using namespace std;
    string func_id, fkind, sym_name;
    node_t ftarget; 
    vector<node_t> args;
    if (is<Ast_node_kind::identifier>(e)) f(e);
    else if (is_binop(e)){
        for_all_leaves_in_expression(as_binop_ref(e).left(), f);
        for_all_leaves_in_expression(as_binop_ref(e).right(), f);
    } else if (is_a_funccall(e,func_id,fkind,sym_name,ftarget,args))
            for (auto e: args) for_all_leaves_in_expression(e,f);
 }

ceps::ast::node_t cepsplugin::plugin_entrypoint(ceps::ast::node_callparameters_t params){
    using namespace std;
    using namespace ceps::ast;
    using namespace ceps::interpreter;

    auto data = get_first_child(params);    
    if (!is<Ast_node_kind::structdef>(data)) return nullptr;
    auto& ceps_struct = *as_struct_ptr(data);
    cout << "cepsplugin::plugin_entrypoint:\n";
    computation_graph comp_graph;
    for(auto e : children(ceps_struct)){
        //cout <<"\t"<< * e << "\n";
        if(is<Ast_node_kind::structdef>(e) && "computation" == name(as_struct_ref(e))){
            // First pass gathers definitions of the form x = RHS
            for (auto ee: children(as_struct_ref(e))){
                if (!is_binop(ee)) continue;
                auto op_name{op_val(as_binop_ref(ee))};
                if (op_name != "=") continue;
                auto lhs{as_binop_ref(ee).left()};
                if (is<Ast_node_kind::identifier>(lhs))
                {
                    if (BACKPROP_DEBUG_MODE) cout << name(as_id_ref(lhs)) << " -> "<< comp_graph.equations.size() << '\n';
                    comp_graph.lhs_ids[name(as_id_ref(lhs))] =comp_graph.equations.size();
                    comp_graph.equations.push_back(as_binop_ref(ee).right());
                }
            }
            // Second pass.
            for (size_t i{}; i < comp_graph.equations.size(); ++i){
                auto& rhs = comp_graph.equations[i];
                if (BACKPROP_DEBUG_MODE) cout << *rhs << '\n';
                for_all_leaves_in_expression(rhs, [](node_t leaf){cout << *leaf << '\n';});
            }
        }
    }
    cout <<"\n\n";
    auto result = mk_struct("result");
    children(*result).push_back(mk_int_node(42));
    return result;
}

extern "C" void init_plugin(IUserdefined_function_registry* smc)
{
  cepsplugin::plugin_master = smc->get_plugin_interface();
  cepsplugin::plugin_master->reg_ceps_phase0plugin("backprop", cepsplugin::plugin_entrypoint);
}					
				