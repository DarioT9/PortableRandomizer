class ArrayTest;
  rand int array1[5];
  rand int array2[6];
  rand int sum_val;
  rand int unique_array[10];

  constraint c_arrays {
    
    // Foreach with relationships
    foreach(array1[i]) {
      array1[i] inside {[1:20]};
      array1[i] % 2 == 0;
    }
    
    // Sum constraint
    foreach(array2[i]) {
      array2[i] inside {[1:10]};
    }

    array2.sum() == sum_val;
    sum_val inside {[20:40]};
    
    // Unique constraint
    unique {unique_array};
    foreach(unique_array[i]) {
      unique_array[i] inside {[0:19]};
    }
  }
endclass : ArrayTest

module test_array_constraints;

    import "DPI-C" function int getRandom(
        string signal_path,
        int unsigned seed
    );

    import "DPI-C" function void randomizerCleanup();

    static longint unsigned seed = $get_initial_random_seed();

    ArrayTest t = new();
    int unsigned N_SAMPLES = 5000;

    initial begin
        $display("========================================================");
        $display("   ARRAY CONSTRAINTS TEST");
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
        int unique_check[$];
        automatic int found[$];
        
        if (use_builtin)
            $display("\n=== TESTING randomize() ===");
        else
            $display("\n=== TESTING getRandom() ===");
        
        repeat (N_SAMPLES) begin
            if (use_builtin) begin
                assert(t.randomize());
            end else begin
                assert(getRandom("test_array_constraints.t", seed));
            end
            
            violations = 0;
            
            // Verify array1
            foreach(t.array1[i]) begin
                if (!(t.array1[i] inside {[1:20]})) begin
                    $display("ERROR: array1[%0d] not in [1:20] (value=%0d)", i, t.array1[i]);
                    violations++;
                end
                
                if ((t.array1[i] % 2 != 0)) begin
                    $display("ERROR: array1[%0d] should be even (value=%0d)", i, t.array1[i]);
                    violations++;
                end
            end
            
            // Verify array2: sum constraint
            computed_sum = 0;
            foreach(t.array2[i]) begin
                if (!(t.array2[i] inside {[1:10]})) begin
                    $display("ERROR: array2[%0d] not in [1:10] (value=%0d)", i, t.array2[i]);
                    violations++;
                end
                computed_sum += t.array2[i];
            end
            
            if (computed_sum != t.sum_val) begin
                $display("ERROR: sum(array2)=%0d != sum_val=%0d", computed_sum, t.sum_val);
                violations++;
            end
            
            if (!(t.sum_val inside {[20:40]})) begin
                $display("ERROR: sum_val not in [20:40] (sum_val=%0d)", t.sum_val);
                violations++;
            end
            
            // Verify unique_array
            unique_check.delete();
            foreach(t.unique_array[i]) begin
                if (!(t.unique_array[i] inside {[0:19]})) begin
                    $display("ERROR: unique_array[%0d] not in [0:19] (value=%0d)", 
                             i, t.unique_array[i]);
                    violations++;
                end
                
                // Check for duplicates
                found = unique_check.find_first_index(x) with (x == t.unique_array[i]);
                if (found.size() > 0) begin
                    $display("ERROR: unique_array has duplicate value %0d at index %0d", 
                             t.unique_array[i], i);
                    violations++;
                end else begin
                    unique_check.push_back(t.unique_array[i]);
                end
            end
            
            if (violations == 0) pass_count++;
        end
        
        $display("\nPassed: %0d/%0d samples", pass_count, N_SAMPLES);
        
        if (pass_count == N_SAMPLES) begin
            $display("SUCCESS: All array constraints satisfied");
        end else begin
            $display("FAILURE: %0d samples violated constraints", N_SAMPLES - pass_count);
        end

        pass_count = 0;
    endtask

endmodule