class DynamicArrayTest;
  rand int dyn_array[];
  rand int size_constrained[];
  rand int relationship_array[];
  rand int sum_target;

  constraint c_dynamic {
    // Simple size constraint
    dyn_array.size() inside {[3:7]};
    foreach(dyn_array[i]) {
      dyn_array[i] inside {[10:50]};
    }
    
    // Size with exact value
    size_constrained.size() == 5;
    foreach(size_constrained[i]) {
      size_constrained[i] inside {[0:100]};
      ! (size_constrained[i] inside {[11:89]});
    }
    
    // Size dependent on another variable
    relationship_array.size() inside {[2:8]};
    relationship_array.sum() == sum_target;
    sum_target inside {[10:30]};
    foreach(relationship_array[i]) {
      relationship_array[i] inside {[1:10]};
    }
  }

    function void set_array_size(string array_name, int size);
        if (array_name == "dyn_array") dyn_array = new[size];
        else if (array_name == "size_constrained") size_constrained = new[size];
        else if (array_name == "relationship_array") relationship_array = new[size];
        else $fatal(1, "Unknown array name: %s", array_name);
    endfunction
endclass

DynamicArrayTest dat_map[string];

module test_dynamic_array;

    import "DPI-C" context function int getRandom(
        string signal_path,
        int unsigned seed
    );

    import "DPI-C" function void randomizerCleanup();
    
    function void allocate_size(
        string class_name,
        string instance_name,
        string array_name,
        int size
    );
        case (class_name)
            "DynamicArrayTest": begin
                if (dat_map.exists(instance_name)) dat_map[instance_name].set_array_size(array_name, size);
                else $fatal(1, "Instance %s of class %s does not exist", instance_name, class_name);
            end
            default: $fatal(1, "Unknown class name: %s", class_name);
        endcase
    endfunction

    export "DPI-C" function allocate_size;

    static longint unsigned seed = $get_initial_random_seed();

    DynamicArrayTest t = new();
    int unsigned N_SAMPLES = 5000;
    
    // Size distribution tracking
    int size_dist_dyn[int];
    int size_dist_rel[int];

    initial begin
        dat_map["t"] = t;

        $display("========================================================");
        $display("   DYNAMIC ARRAY CONSTRAINTS TEST");
        $display("========================================================");

        // Test custom randomizer
        run_test(1'b0);
        
        // Test native randomize
        run_test(1'b1);
        
        randomizerCleanup();
        $finish;
    end

    task run_test(bit use_builtin);
        static int pass_count = 0;
        int violations;
        int computed_sum;
        
        if (use_builtin)
            $display("\n=== TESTING randomize() ===");
        else
            $display("\n=== TESTING getRandom() ===");
        
        // Reset distributions
        size_dist_dyn.delete();
        size_dist_rel.delete();
        
        repeat (N_SAMPLES) begin
            if (use_builtin) begin
                assert(t.randomize());
            end else begin
                assert(getRandom("test_dynamic_array.t", seed));
            end
            
            violations = 0;
            
            // Verify dyn_array
            if (!(t.dyn_array.size() inside {[3:7]})) begin
                $display("ERROR: dyn_array.size() not in [3:7] (size=%0d)", t.dyn_array.size());
                violations++;
            end else begin
                if (!size_dist_dyn.exists(t.dyn_array.size()))
                    size_dist_dyn[t.dyn_array.size()] = 0;
                size_dist_dyn[t.dyn_array.size()]++;
            end
            
            foreach(t.dyn_array[i]) begin
                if (!(t.dyn_array[i] inside {[10:50]})) begin
                    $display("ERROR: dyn_array[%0d] not in [10:50] (value=%0d)", 
                             i, t.dyn_array[i]);
                    violations++;
                end
            end
            
            // Verify size_constrained
            if (t.size_constrained.size() != 5) begin
                $display("ERROR: size_constrained.size() != 5 (size=%0d)", 
                         t.size_constrained.size());
                violations++;
            end
            
            foreach(t.size_constrained[i]) begin
                if (!(t.size_constrained[i] inside {[0:10], [90:100]})) begin
                    $display("ERROR: size_constrained[%0d] not in [0:10] U [90:100] (value=%0d)", 
                             i, t.size_constrained[i]);
                    violations++;
                end
            end
            
            // Verify relationship_array
            if (!(t.relationship_array.size() inside {[2:8]})) begin
                $display("ERROR: relationship_array.size() not in [2:8] (size=%0d)", 
                         t.relationship_array.size());
                violations++;
            end else begin
                if (!size_dist_rel.exists(t.relationship_array.size()))
                    size_dist_rel[t.relationship_array.size()] = 0;
                size_dist_rel[t.relationship_array.size()]++;
            end
            
            computed_sum = 0;
            foreach(t.relationship_array[i]) begin
                if (!(t.relationship_array[i] inside {[1:10]})) begin
                    $display("ERROR: relationship_array[%0d] not in [1:10] (value=%0d)", 
                             i, t.relationship_array[i]);
                    violations++;
                end
                computed_sum += t.relationship_array[i];
            end
            
            if (computed_sum != t.sum_target) begin
                $display("ERROR: sum(relationship_array)=%0d != sum_target=%0d", 
                         computed_sum, t.sum_target);
                violations++;
            end
            
            if (!(t.sum_target inside {[10:30]})) begin
                $display("ERROR: sum_target not in [10:30] (sum_target=%0d)", t.sum_target);
                violations++;
            end
            
            if (violations == 0) pass_count++;
        end
        
        $display("\nPassed: %0d/%0d samples", pass_count, N_SAMPLES);
        
        // Display size distributions
        $display("\ndyn_array size distribution:");
        foreach (size_dist_dyn[sz]) begin
            $display("  size %0d: %0d times (%.2f%%)", sz, size_dist_dyn[sz],
                     100.0 * size_dist_dyn[sz] / N_SAMPLES);
        end
        
        $display("\nrelationship_array size distribution:");
        foreach (size_dist_rel[sz]) begin
            $display("  size %0d: %0d times (%.2f%%)", sz, size_dist_rel[sz],
                     100.0 * size_dist_rel[sz] / N_SAMPLES);
        end
        
        if (pass_count == N_SAMPLES) begin
            $display("\nSUCCESS: All dynamic array constraints satisfied");
        end else begin
            $display("\nFAILURE: %0d samples violated constraints", N_SAMPLES - pass_count);
        end

        pass_count = 0; // Reset for next run
    endtask

endmodule